//! Desktop Exec expansion without shell interpretation. UTF-16 keeps the Qt ABI lossless.
use core::{ffi::c_void, slice};

#[repr(C)]
#[derive(Clone, Copy)]
pub struct Text {
    data: *const u16,
    size: usize,
}

impl Text {
    fn view(units: &[u16]) -> Self {
        Self {
            data: units.as_ptr(),
            size: units.len(),
        }
    }

    // Caller owns the Qt buffers for the duration of the synchronous call.
    unsafe fn units<'a>(self) -> &'a [u16] {
        if self.size == 0 || self.data.is_null() || self.size > isize::MAX as usize / 2 {
            &[]
        } else {
            unsafe { slice::from_raw_parts(self.data, self.size) }
        }
    }
}

#[repr(u8)]
#[derive(Debug, PartialEq, Eq)]
enum Error {
    None = 0,
    CommandTooLong = 1,
    TooManyArguments = 2,
    ArgumentTooLong = 3,
    MalformedQuoting = 4,
}

fn whitespace(unit: u16) -> bool {
    matches!(unit, 0x0009..=0x000d | 0x0020 | 0x0085 | 0x00a0 | 0x1680 | 0x2000..=0x200a | 0x2028 | 0x2029 | 0x202f | 0x205f | 0x3000)
}

fn tokenize(exec: &[u16]) -> Result<Vec<Vec<u16>>, Error> {
    if exec.len() > 4096 {
        return Err(Error::CommandTooLong);
    }
    let mut tokens = Vec::new();
    let mut current = Vec::new();
    let (mut single, mut double, mut escaping) = (false, false, false);
    for &ch in exec {
        if escaping {
            current.push(ch);
            escaping = false;
        } else if ch == b'\\' as u16 {
            escaping = true;
        } else if ch == b'\'' as u16 && !double {
            single = !single;
        } else if ch == b'"' as u16 && !single {
            double = !double;
        } else if whitespace(ch) && !single && !double {
            if !current.is_empty() {
                tokens.push(std::mem::take(&mut current));
                if tokens.len() > 128 {
                    return Err(Error::TooManyArguments);
                }
            }
        } else {
            current.push(ch);
        }
        if current.len() > 1024 {
            return Err(Error::ArgumentTooLong);
        }
    }
    if escaping || single || double {
        return Err(Error::MalformedQuoting);
    }
    if !current.is_empty() {
        tokens.push(current);
        if tokens.len() > 128 {
            return Err(Error::TooManyArguments);
        }
    }
    Ok(tokens)
}

fn expand(exec: &[u16], name: &[u16], icon: &[u16], path: &[u16]) -> Result<Vec<Vec<u16>>, Error> {
    let mut argv = Vec::new();
    for token in tokenize(exec)? {
        let mut expanded = Vec::new();
        let mut iter = token.into_iter();
        while let Some(ch) = iter.next() {
            if ch != b'%' as u16 {
                expanded.push(ch);
                continue;
            }
            match iter.next() {
                Some(37) => expanded.push(37),
                Some(105) => {
                    if !icon.is_empty() {
                        argv.push("--icon".encode_utf16().collect());
                        argv.push(icon.to_vec());
                    }
                }
                Some(99) => expanded.extend_from_slice(name),
                Some(107) => expanded.extend_from_slice(path),
                Some(102 | 70 | 117 | 85) => {}
                Some(code) => expanded.extend([37, code]),
                None => expanded.push(37),
            }
        }
        if !expanded.is_empty() {
            argv.push(expanded);
        }
    }
    Ok(argv)
}

/// # Safety
/// All input views must be live and readable for this call. The callback must
/// copy the output view synchronously and must not unwind across the ABI.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn astrea_expand_desktop_exec(
    exec: Text,
    name: Text,
    icon: Text,
    path: Text,
    emit: extern "C" fn(*mut c_void, Text),
    context: *mut c_void,
) -> u8 {
    let result = expand(
        unsafe { exec.units() },
        unsafe { name.units() },
        unsafe { icon.units() },
        unsafe { path.units() },
    );
    match result {
        Ok(argv) => {
            for arg in &argv {
                emit(context, Text::view(arg));
            }
            Error::None as u8
        }
        Err(error) => error as u8,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn utf(s: &str) -> Vec<u16> {
        s.encode_utf16().collect()
    }
    fn run(s: &str) -> Result<Vec<String>, Error> {
        expand(&utf(s), &utf("A B"), &utf("icon"), &utf("/app.desktop")).map(|args| {
            args.iter()
                .map(|arg| String::from_utf16(arg).unwrap())
                .collect()
        })
    }
    #[test]
    fn expands_fields_without_retokenizing() {
        assert_eq!(
            run(r#"app "x y" %i %c %k %U %% %q"#).unwrap(),
            [
                "app",
                "x y",
                "--icon",
                "icon",
                "A B",
                "/app.desktop",
                "%",
                "%q"
            ]
        );
    }
    #[test]
    fn rejects_malformed_and_oversized_tokens() {
        assert_eq!(run("app 'bad"), Err(Error::MalformedQuoting));
        assert_eq!(run(&"a ".repeat(129)), Err(Error::TooManyArguments));
        assert_eq!(run(&"a".repeat(1025)), Err(Error::ArgumentTooLong));
        assert_eq!(run(&"\\a".repeat(1025)), Err(Error::ArgumentTooLong));
        assert_eq!(run(&"a".repeat(4097)), Err(Error::CommandTooLong));
    }
    #[test]
    fn preserves_unicode_and_literal_shell_characters() {
        assert_eq!(
            run("app café 🚀 '$(echo hi)'").unwrap(),
            ["app", "café", "🚀", "$(echo hi)"]
        );
    }
}
