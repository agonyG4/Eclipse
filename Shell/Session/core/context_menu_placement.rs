//! Context menu geometry in output-local logical coordinates.
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct Rect {
    left: i32,
    top: i32,
    right: i32,
    bottom: i32,
    width: i32,
    height: i32,
    center_x: i32,
}
#[repr(C)]
pub struct Request {
    output: Rect,
    source: Rect,
    parent: Rect,
    width: i32,
    height: i32,
    x: i32,
    y: i32,
    preferred_top: i32,
    margin: i32,
    kind: u8,
    rtl: u8,
}
#[repr(C)]
#[derive(Debug, PartialEq, Eq)]
pub struct Result {
    x: i32,
    y: i32,
    flip_x: u8,
    flip_y: u8,
}
fn narrow(n: i64) -> i32 {
    n.clamp(i32::MIN as i64, i32::MAX as i64) as i32
}
#[unsafe(no_mangle)]
pub extern "C" fn astrea_context_menu_place(r: Request) -> Result {
    let (w, h, m) = (
        i64::from(r.width.max(0)),
        i64::from(r.height.max(0)),
        i64::from(r.margin.max(0)),
    );
    let (ow, oh) = (i64::from(r.output.width), i64::from(r.output.height));
    let (hm, vm) = (
        if w + 2 * m <= ow { m } else { 0 },
        if h + 2 * m <= oh { m } else { 0 },
    );
    let (left, top) = (i64::from(r.output.left) + hm, i64::from(r.output.top) + vm);
    let right = i64::from(r.output.left) + (ow - w - hm).max(0);
    let bottom = i64::from(r.output.top) + (oh - h - vm).max(0);
    let (mut x, mut y) = (i64::from(r.x), i64::from(r.y));
    let (mut fx, mut fy) = (false, false);
    match r.kind {
        0 => {
            if x > right {
                x -= w;
                fx = true;
            }
            if y > bottom {
                y -= h;
                fy = true;
            }
        }
        1 => {
            x = i64::from(r.source.left);
            y = i64::from(r.source.bottom) + 1;
            if y > bottom {
                y = i64::from(r.source.top) - h;
                fy = true;
            }
        }
        2 => {
            x = i64::from(r.source.left) + i64::from(r.source.width) / 2 - w / 2;
            y = i64::from(r.preferred_top);
        }
        3 => {
            x = i64::from(r.source.center_x) - w / 2;
            y = i64::from(r.source.top) - h;
            if y < top {
                y = i64::from(r.source.bottom) + 1;
                fy = true;
            }
        }
        4 => {
            y = i64::from(r.parent.top);
            if r.rtl != 0 {
                x = i64::from(r.parent.left) - w;
                if x < left {
                    x = i64::from(r.parent.right) + 1;
                    fx = true;
                }
            } else {
                x = i64::from(r.parent.right) + 1;
                if x > right {
                    x = i64::from(r.parent.left) - w;
                    fx = true;
                }
            }
        }
        _ => {}
    }
    Result {
        x: narrow(x.clamp(left, right.max(left))),
        y: narrow(y.clamp(top, bottom.max(top))),
        flip_x: u8::from(fx),
        flip_y: u8::from(fy),
    }
}
#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn point_flip_and_margin_with_oversize() {
        let mut r = Request {
            output: Rect {
                width: 100,
                height: 80,
                ..Default::default()
            },
            source: Rect::default(),
            parent: Rect::default(),
            width: 40,
            height: 30,
            x: 95,
            y: 75,
            preferred_top: 0,
            margin: 8,
            kind: 0,
            rtl: 0,
        };
        assert_eq!(
            astrea_context_menu_place(Request { ..r }),
            Result {
                x: 52,
                y: 42,
                flip_x: 1,
                flip_y: 1
            }
        );
        r.width = i32::MAX;
        r.height = i32::MAX;
        r.margin = i32::MAX;
        assert_eq!(
            astrea_context_menu_place(r),
            Result {
                x: 0,
                y: 0,
                flip_x: 1,
                flip_y: 1
            }
        );
    }
}
