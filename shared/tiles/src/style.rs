//! macOS Tahoe icon styles (Dark, Clear, Tinted) over any app icon.
//!
//! The input is a finished 512 px icon: one of our tiles or the theme's own
//! art. It is taken apart into the squircle, the tile's own colour (a smooth
//! surface fitted to its edge band, as retiling does it) and the glyph, the
//! part that stands off that surface. The glyph is then set again on the
//! style's tile:
//!   Dark    dark tile, the glyph in its own colours, dark ones lifted; a
//!           white glyph on a coloured tile takes that colour, a
//!           mostly black one turns light
//!   Clear   glass as iOS 26 draws it: light glass frosts, dark glass dims
//!           what is behind it; the glyph is white with its secondary parts
//!           in greys, over a soft shadow
//!   Tinted  the glyph as one tone of the tint, on a dark tile (dark mode) or
//!           on the tint itself (light mode)
//! Art that is not a tile (a shaped logo) is the glyph as a whole; a tile with
//! no smooth backdrop (a picture) keeps its picture, toned for Clear/Tinted.
//! On a dark tinted tile, a flat backdrop can also be keyed from the edges.
//! Pictures without a separable backdrop are inset to leave a dark frame.

use crate::fit::{self, Field};
use crate::glyph_layers::{self, GlyphLayers};
use crate::look;
use crate::look::{C, MARGIN, TILE, layers, rim_layer, squircle, tile_rows, DARK_BOT, DARK_HL, DARK_HL_SPAN, DARK_TOP};
use crate::raster::{Img, Plane, Rgb, alpha_composite, chroma, luma, resized, to_byte};

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Style {
    Dark = 1,
    Clear = 2,
    Tinted = 3,
}

impl Style {
    pub fn from_u32(v: u32) -> Option<Self> {
        match v {
            1 => Some(Self::Dark),
            2 => Some(Self::Clear),
            3 => Some(Self::Tinted),
            _ => None,
        }
    }
}

/// How the icon came apart.
struct Parts {
    /// squircle coverage, 0..255, of the tile being drawn
    mask: Plane,
    /// how much each pixel is glyph, 0..1
    weight: Vec<f64>,
    /// the tile's own mean colour (None for a shaped logo)
    backdrop: Option<Rgb>,
    /// Opaque tile art whose backdrop could not be separated from the picture.
    full_bleed: bool,
    edge_cutout: bool,
    /// glyph tone 0..1 per pixel: its luma, stretched over the glyph's range
    tone: Vec<f64>,
    /// the glyph's grey parts are mostly dark: Dark turns all of them light,
    /// as one negative, so a drawn grey glyph keeps its shading in order
    invert_grey: bool,
    /// 1 where the glyph has its dominant brightness, falling toward 0 for
    /// parts unlike it: Clear draws the main shape white and the rest grey
    prominence: Vec<f64>,
    /// the glyph's colour layers, when it reduces to a few flat colours
    layers: Option<GlyphLayers>,
    /// the source with a keyed backdrop taken back out of its edge pixels
    despilled: Img,
}

fn smoothstep(e0: f64, e1: f64, x: f64) -> f64 {
    let t = ((x - e0) / (e1 - e0)).clamp(0.0, 1.0);
    t * t * (3.0 - 2.0 * t)
}

fn mix(a: &Rgb, b: &Rgb, t: f64) -> Rgb {
    [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]
}

fn scale(c: &Rgb, k: f64) -> Rgb {
    [c[0] * k, c[1] * k, c[2] * k]
}

/// `c` moved to luma `l` (0..1) keeping its hue, clipped into gamut.
fn with_luma(c: &Rgb, l: f64) -> Rgb {
    let cur = luma(c).max(1e-3);
    let k = l / cur;
    let mut out = scale(c, k);
    let over = out.iter().cloned().fold(0.0, f64::max);
    if over > 255.0 {
        // past white: blend toward it instead of clipping the hue away
        let white = [255.0; 3];
        let clipped = scale(&out, 255.0 / over);
        let need = (l - luma(&clipped)).max(0.0) / (1.0 - luma(&clipped)).max(1e-3);
        out = mix(&clipped, &white, need.clamp(0.0, 1.0));
    }
    out
}

/// Sample inside the edge, past any rim light or outline on the finished icon.
fn icon_edge_samples(src: &Img) -> Vec<fit::Sample> {
    use std::sync::OnceLock;
    static BAND: OnceLock<Plane> = OnceLock::new();
    let band = BAND.get_or_init(|| squircle(6.0).subtract(&squircle(24.0)));
    let mut samples = Vec::new();
    for y in (MARGIN..MARGIN + TILE).step_by(2) {
        for x in (MARGIN..MARGIN + TILE).step_by(2) {
            if band.at(x, y) >= 200 && src.alpha(x, y) >= 250 {
                samples.push(fit::Sample { x: x as f64, y: y as f64, c: src.rgb(x, y) });
            }
        }
    }
    samples
}

/// Fit a smooth surface to the icon's own tile.
fn icon_backdrop(samples: &[fit::Sample]) -> Option<fit::Fit> {
    if samples.len() < 100 {
        return None;
    }
    let mut keep = samples.to_vec();
    let mut fitted = None;
    // Allow several rounds for large edge-touching logos to stop biasing the fit.
    for _ in 0..6 {
        let f = fit::surface(&keep, 6)?;
        keep = samples.iter().copied().filter(|s| fit::off(&s.c, &fit::at(&f, s.x, s.y)) <= 16.0).collect();
        fitted = Some(f);
    }
    // A logo touching the edge can bias the initial fit. Let outlier removal
    // converge before deciding whether the band describes a smooth backdrop.
    if (keep.len() as f64) < 0.70 * samples.len() as f64 {
        // A large corner badge can pull the least-squares fit away from even
        // a flat background. Seed a second fit from the band's median colour,
        // then apply the same residual and coverage checks as the first fit.
        let mut median = [0.0; 3];
        for (channel, value) in median.iter_mut().enumerate() {
            let mut values: Vec<f64> = samples.iter().map(|s| s.c[channel]).collect();
            values.sort_by(f64::total_cmp);
            *value = values[values.len() / 2];
        }
        keep = samples.iter().copied().filter(|s| fit::off(&s.c, &median) <= 32.0).collect();
        for _ in 0..6 {
            let f = fit::surface(&keep, 6)?;
            keep = samples.iter().copied().filter(|s| fit::off(&s.c, &fit::at(&f, s.x, s.y)) <= 16.0).collect();
            fitted = Some(f);
        }
        if (keep.len() as f64) < 0.70 * samples.len() as f64 {
            return None;
        }
    }
    fitted
}

/// A vertical gradient can remain visible along one side of a large subject.
fn vertical_backdrop(samples: &[fit::Sample]) -> Option<fit::Fit> {
    [true, false].into_iter().filter_map(|left| {
        let side: Vec<_> = samples.iter().copied().filter(|s| {
            if left { s.x < (MARGIN + 64) as f64 } else { s.x > (C - MARGIN - 64) as f64 }
        }).collect();
        let fit = fit::vertical_surface(&side)?;
        let top = fit::at(&fit, 0.0, 128.0);
        let bottom = fit::at(&fit, 0.0, 384.0);
        if fit::off(&top, &bottom) < 32.0 || chroma(&top).min(chroma(&bottom)) < 64.0 {
            return None;
        }
        let matches = |s: &&fit::Sample| fit::off(&s.c, &fit::at(&fit, s.x, s.y)) <= 14.0;
        let support = samples.iter().filter(matches).count();
        if side.iter().filter(matches).count() * 5 < side.len() * 4
            || support * 3 < samples.len()
        {
            return None;
        }
        Some((support, fit))
    }).max_by_key(|(support, _)| *support).map(|(_, fit)| fit)
}

fn dark_neutral(color: &Rgb) -> bool {
    chroma(color) <= 28.0 && luma(color) <= 0.26
}

fn light_neutral(color: &Rgb) -> bool {
    chroma(color) <= 20.0 && luma(color) >= 0.85
}

/// A neutral tile can span multiple colour buckets while a vivid logo
/// dominates each side of the edge. Fit the neutral samples together.
fn neutral_backdrop(samples: &[fit::Sample]) -> Option<fit::Fit> {
    let neutral: Vec<_> = samples.iter().copied().filter(|sample| {
        chroma(&sample.c) <= 16.0 && luma(&sample.c) < 0.33
    }).collect();
    let vivid = samples.iter().filter(|sample| chroma(&sample.c) >= 64.0).count();
    if neutral.len() < 100 || neutral.len() * 3 < samples.len() || vivid * 3 < samples.len() {
        return None;
    }
    let backdrop = fit::vertical_surface(&neutral)?;
    let support = neutral.iter().filter(|sample| {
        fit::off(&sample.c, &fit::at(&backdrop, 0.0, sample.y)) <= 14.0
    }).count();
    (support * 5 >= neutral.len() * 4).then_some(backdrop)
}

/// Find a distinctive flat colour, including dark neutral backdrops.
fn flat_backdrop(samples: &[fit::Sample]) -> Option<Rgb> {
    let mut bins = [(0, [0.0; 3]); 512];
    for sample in samples {
        if chroma(&sample.c) < 64.0 && !dark_neutral(&sample.c) && !light_neutral(&sample.c) {
            continue;
        }
        let [r, g, b] = sample.c.map(|channel| channel as usize / 32);
        let (count, sum) = &mut bins[(r * 8 + g) * 8 + b];
        *count += 1;
        for (channel, value) in sum.iter_mut().enumerate() {
            *value += sample.c[channel];
        }
    }
    let (count, sum) = bins.into_iter().max_by_key(|(count, _)| *count)?;
    (count >= 100 && count * 5 >= samples.len()).then(|| scale(&sum, 1.0 / count as f64))
}

/// Remove matching pixels connected to the edge, keeping colours enclosed by the subject.
fn key_background(src: &Img, samples: &[fit::Sample], weight: &mut [f64], despilled: &mut Img) -> bool {
    let rows: Vec<_> = if let Some(fit) = neutral_backdrop(samples).or_else(|| vertical_backdrop(samples)) {
        (0..C).map(|y| fit::at(&fit, 0.0, y as f64)).collect()
    } else if let Some(color) = flat_backdrop(samples) {
        vec![color; C]
    } else {
        return false;
    };
    let dark_background = dark_neutral(&rows[C / 2]);
    let (solid, feather) = if dark_background { (14.0, 38.0) } else { (24.0, 52.0) };
    let mask = &layers().mask;
    let mut pending = std::collections::VecDeque::new();
    let mut visited = vec![false; C * C];
    for sample in samples {
        let y = sample.y as usize;
        if fit::off(&sample.c, &rows[y]) <= solid {
            let i = y * C + sample.x as usize;
            visited[i] = true;
            pending.push_back(i);
        }
    }
    while let Some(i) = pending.pop_front() {
        let (x, y) = (i % C, i / C);
        let distance = fit::off(&src.rgb(x, y), &rows[y]);
        let keep = smoothstep(solid, feather, distance);
        weight[i] *= keep;
        if keep > 0.05 && keep < 1.0 {
            // An edge pixel is part subject, part backdrop: take the backdrop
            // back out of its colour so no yellow rim follows the cut.
            let px = src.rgb(x, y);
            let pure: Rgb = std::array::from_fn(|c| ((px[c] - (1.0 - keep) * rows[y][c]) / keep).clamp(0.0, 255.0));
            despilled.set_rgb(x, y, &pure);
        }
        // The squircle has an empty margin on every side.
        for j in [i - 1, i + 1, i - C, i + C] {
            if mask.p[j] != 0 && !visited[j] {
                visited[j] = true;
                if fit::off(&src.rgb(j % C, j / C), &rows[j / C]) < feather {
                    pending.push_back(j);
                }
            }
        }
    }
    true
}

fn glyph_weight(pixel: &Rgb, background: &Rgb) -> f64 {
    let weight = smoothstep(12.0, 44.0, fit::off(pixel, background));
    if chroma(background) < 45.0 {
        return weight;
    }
    let ratio = luma(pixel) / luma(background).max(0.01);
    let shadow = scale(background, ratio);
    // A translucent black shadow preserves the hue of the colour under it.
    // Keep opaque dark glyphs, and keep secondary artwork of a different hue.
    let neutral_shading = 1.0 - smoothstep(2.0, 7.0, fit::off(pixel, &shadow));
    weight * (1.0 - neutral_shading * smoothstep(0.53, 0.75, ratio))
}

/// The edge band only pins the backdrop near the edge: a vignette or a glow
/// behind the subject (Grounded's parchment) bends away from it inside. Grow
/// the fit over interior pixels that continue the backdrop smoothly, a few
/// steps at a time, so the glyph itself never joins it.
fn interior_backdrop(src: &Img, band: &[fit::Sample], mut f: fit::Fit) -> fit::Fit {
    let mask = &layers().mask;
    for _ in 0..3 {
        let field = Field::new(&f);
        let mut keep: Vec<fit::Sample> = band.iter().copied()
            .filter(|s| fit::off(&s.c, field.get(s.x as usize, s.y as usize)) <= 16.0)
            .collect();
        for y in (MARGIN..MARGIN + TILE).step_by(4) {
            for x in (MARGIN..MARGIN + TILE).step_by(4) {
                if mask.at(x, y) < 250 || src.alpha(x, y) < 250 {
                    continue;
                }
                let c = src.rgb(x, y);
                if fit::off(&c, field.get(x, y)) <= 18.0 {
                    keep.push(fit::Sample { x: x as f64, y: y as f64, c });
                }
            }
        }
        match fit::surface(&keep, 6) {
            Some(next) => f = next,
            None => break,
        }
    }
    f
}

/// A theme tile bakes a light rim and an outline into its edge. Near the edge
/// a pixel is glyph only when the art also continues inward from it, as
/// Steam's arm does: a thin rim line does not.
fn drop_rim(weight: &mut [f64]) {
    static INNER: std::sync::OnceLock<Plane> = std::sync::OnceLock::new();
    let inner = INNER.get_or_init(|| squircle(14.0));
    let src = weight.to_vec();
    let h = C as f64 / 2.0;
    for y in MARGIN..MARGIN + TILE {
        for x in MARGIN..MARGIN + TILE {
            let i = y * C + x;
            let keep = f64::from(inner.at(x, y)) / 255.0;
            if keep >= 1.0 || src[i] <= 0.0 {
                continue;
            }
            let (dx, dy) = (h - x as f64, h - y as f64);
            let d = dx.hypot(dy).max(1.0);
            let probe = |k: f64| {
                let (px, py) = ((x as f64 + dx / d * k) as usize, (y as f64 + dy / d * k) as usize);
                src[py * C + px]
            };
            let inward = probe(16.0).min(probe(24.0));
            weight[i] = src[i] * (keep + (1.0 - keep) * inward);
        }
    }
}

/// Grain, dust and paper texture leave hundreds of specks off any smooth
/// backdrop. When an icon has that many, small specks are texture, not art.
fn drop_specks(weight: &mut [f64]) {
    let n = C * C;
    let mut label = vec![u32::MAX; n];
    let mut comps: Vec<(usize, Vec<usize>)> = Vec::new();
    for start in 0..n {
        if weight[start] <= 0.25 || label[start] != u32::MAX {
            continue;
        }
        let id = comps.len() as u32;
        let mut stack = vec![start];
        let mut pixels = Vec::new();
        label[start] = id;
        while let Some(i) = stack.pop() {
            pixels.push(i);
            let (x, y) = (i % C, i / C);
            for (nx, ny) in [(x.wrapping_sub(1), y), (x + 1, y), (x, y.wrapping_sub(1)), (x, y + 1)] {
                if nx < C && ny < C {
                    let j = ny * C + nx;
                    if label[j] == u32::MAX && weight[j] > 0.25 {
                        label[j] = id;
                        stack.push(j);
                    }
                }
            }
        }
        comps.push((pixels.len(), pixels));
    }
    const SPECK: usize = 260;
    let specks = comps.iter().filter(|(size, _)| *size < SPECK).count();
    if specks < 40 {
        return;
    }
    let mut keep = vec![0.0; n];
    for (size, pixels) in &comps {
        if *size >= SPECK {
            for &i in pixels {
                keep[i] = 1.0;
            }
        }
    }
    // Soft glyph edges below the label threshold follow their component.
    crate::raster::blur_plane(&mut keep, C, C, 1.5);
    for (w, k) in weight.iter_mut().zip(&keep) {
        *w *= (k * 2.5).min(1.0);
    }
}

fn decompose(src: &Img, allow_flat_cutout: bool) -> Parts {
    let l = layers();
    let n = C * C;
    // Tile art covers the squircle; anything else is a shaped logo.
    let mut inside = 0u64;
    let mut miss = 0u64;
    for y in 0..C {
        for x in 0..C {
            let m = l.mask.at(x, y) as u64;
            inside += m;
            if src.alpha(x, y) <= 200 {
                miss += m;
            }
        }
    }
    let tile_art = (miss as f64) <= 0.03 * inside as f64;
    let samples = if tile_art { icon_edge_samples(src) } else { Vec::new() };
    let fitted_backdrop = icon_backdrop(&samples);
    let mut keyed_background = false;

    let mut weight = vec![0.0; n];
    let mut backdrop = None;
    let mut backdrop_field = None;
    let mut despilled = src.clone();
    if tile_art {
        match fitted_backdrop {
            Some(f) => {
                let f = interior_backdrop(src, &samples, f);
                let field = Field::new(&f);
                let mut sum = [0.0; 3];
                let mut cnt = 0.0;
                for y in MARGIN..MARGIN + TILE {
                    for x in MARGIN..MARGIN + TILE {
                        let i = y * C + x;
                        if l.mask.at(x, y) == 0 {
                            continue;
                        }
                        let bg = field.get(x, y);
                        let px = src.rgb(x, y);
                        let w = glyph_weight(&px, bg);
                        weight[i] = w * src.alpha(x, y) as f64 / 255.0;
                        if w < 0.5 {
                            for c in 0..3 {
                                sum[c] += bg[c];
                            }
                            cnt += 1.0;
                        }
                    }
                }
                if cnt > 0.0 {
                    backdrop = Some(scale(&sum, 1.0 / cnt));
                }
                drop_rim(&mut weight);
                drop_specks(&mut weight);
                backdrop_field = Some(field);
            }
            None => {
                for (i, w) in weight.iter_mut().enumerate() {
                    *w = src.alpha(i % C, i / C) as f64 / 255.0;
                }
                if allow_flat_cutout {
                    keyed_background = key_background(src, &samples, &mut weight, &mut despilled);
                }
            }
        }
    } else {
        for y in 0..C {
            for x in 0..C {
                weight[y * C + x] = src.alpha(x, y) as f64 / 255.0;
            }
        }
    }

    if keyed_background {
        // The source tile's rim is baked into its colours. Exclude it before
        // scaling the cutout, with a soft edge where the subject meets the rim.
        static INTERIOR: std::sync::OnceLock<Plane> = std::sync::OnceLock::new();
        let interior = INTERIOR.get_or_init(|| squircle(13.0).blurred(1.5));
        for (weight, &coverage) in weight.iter_mut().zip(&interior.p) {
            *weight *= f64::from(coverage) / 255.0;
        }
    }

    // Tone: luma stretched between the glyph's 5th and 95th percentile, so a
    // one-colour glyph is one tone and a drawn one keeps its shading.
    let mut lumas: Vec<f64> = (0..n)
        .filter(|&i| weight[i] > 0.6)
        .map(|i| luma(&src.rgb(i % C, i / C)))
        .collect();
    lumas.sort_by(f64::total_cmp);
    let (lo, hi) = if lumas.len() > 20 {
        (lumas[lumas.len() / 20], lumas[lumas.len() * 19 / 20])
    } else {
        (0.0, 1.0)
    };
    let median = if lumas.len() > 20 { lumas[lumas.len() / 2] } else { 1.0 };
    let spread = (median - lo).max(hi - median).max(0.12);
    let prominence = (0..n)
        .map(|i| {
            if weight[i] <= 0.0 || hi - lo < 0.12 {
                return 1.0;
            }
            1.0 - ((luma(&src.rgb(i % C, i / C)) - median).abs() / spread).clamp(0.0, 1.0)
        })
        .collect();
    let tone = (0..n)
        .map(|i| {
            if weight[i] <= 0.0 {
                return 1.0;
            }
            if hi - lo < 0.12 {
                1.0
            } else {
                ((luma(&src.rgb(i % C, i / C)) - lo) / (hi - lo)).clamp(0.0, 1.0)
            }
        })
        .collect();

    let (mut dark_grey, mut grey) = (0.0, 0.0);
    for (i, &w) in weight.iter().enumerate() {
        if w > 0.6 {
            let c = src.rgb(i % C, i / C);
            if chroma(&c) < 28.0 {
                grey += w;
                if luma(&c) < 0.4 {
                    dark_grey += w;
                }
            }
        }
    }
    let invert_grey = grey > 0.0 && dark_grey > 0.5 * grey;
    let picture = keyed_background || (tile_art && fitted_backdrop.is_none());
    let layers = if picture { None } else { glyph_layers::segment(src, &weight, backdrop_field.as_ref()) };

    Parts { mask: l.mask.clone(), weight, backdrop, full_bleed: tile_art && fitted_backdrop.is_none() && !keyed_background, edge_cutout: keyed_background, tone, invert_grey, prominence, layers, despilled }
}

/// A tile filled row by row with `rows`, at `alpha` (0..1) per row.
fn fill_tile(mask: &Plane, rows: &[Rgb], alpha: &dyn Fn(usize) -> f64) -> Img {
    let mut out = Img::new(C, C);
    for y in 0..C {
        let a = alpha(y);
        for x in 0..C {
            let m = mask.at(x, y);
            if m == 0 {
                continue;
            }
            let i = out.idx(x, y);
            out.p[i] = to_byte(rows[y][0]);
            out.p[i + 1] = to_byte(rows[y][1]);
            out.p[i + 2] = to_byte(rows[y][2]);
            out.p[i + 3] = to_byte(m as f64 * a);
        }
    }
    out
}

fn shadow(alpha_scale: f64) -> Img {
    let mut s = layers().shadow.clone();
    for px in s.p.chunks_mut(4) {
        px[3] = to_byte(px[3] as f64 * alpha_scale);
    }
    s
}

/// A light 1 px line just inside the squircle: the glass's edge.
fn glass_edge(mask: &Plane, top: f64, bottom: f64) -> Img {
    let l = layers();
    let mut out = Img::new(C, C);
    for y in 0..C {
        let t = ((y as f64 - MARGIN as f64) / TILE as f64).clamp(0.0, 1.0);
        let a = top + (bottom - top) * t;
        for x in 0..C {
            let ring = mask.at(x, y) as f64 - l.mask_inner1.at(x, y) as f64;
            if ring > 0.0 {
                let i = out.idx(x, y);
                out.p[i..i + 3].copy_from_slice(&[255, 255, 255]);
                out.p[i + 3] = to_byte(ring * a);
            }
        }
    }
    out
}

/// Light and nearly colourless: the part of a glyph Dark recolours with the
/// brand (see `glyph_colour`).
fn whitish(c: &Rgb) -> bool {
    let l = luma(c);
    l > 0.55 && chroma(c) / (255.0 * l).max(1.0) < 0.32
}

/// Hue difference in degrees.
fn hue_gap(a: &Rgb, b: &Rgb) -> f64 {
    let hue = |c: &Rgb| {
        let (r, g, b) = (c[0], c[1], c[2]);
        (3f64.sqrt() * (g - b)).atan2(2.0 * r - g - b).to_degrees()
    };
    let d = (hue(a) - hue(b)).abs() % 360.0;
    d.min(360.0 - d)
}

/// The glyph's colour at pixel `i` for a style.
fn glyph_colour(style: Style, dark: bool, tint: &Rgb, src_px: &Rgb, tone: f64, backdrop: Option<&Rgb>, invert_grey: bool) -> Rgb {
    match style {
        Style::Dark => {
            let c = chroma(src_px);
            let l = luma(src_px);
            let sat = c / (255.0 * l).max(1.0);
            match backdrop {
                // A white glyph on a coloured tile takes the tile's colour, its
                // shading kept as brightness so layers stay apart. How white a
                // pixel is fades in smoothly, so Discord's glyph has no band.
                Some(bg) if chroma(bg) > 60.0 && l > 0.45 && sat < 0.32 => {
                    let w = (1.0 - smoothstep(0.12, 0.32, sat)) * smoothstep(0.45, 0.65, l);
                    // The brand colour at its own brightness (Claude stays
                    // terracotta), lifted only when too dark to read on the
                    // dark tile (Steam's navy); shading keeps a layer order.
                    let base = luma(bg).max(0.50);
                    mix(src_px, &with_luma(bg, base * (0.80 + 0.20 * tone)), w)
                }
                // A grey glyph that is mostly dark turns light as a whole.
                _ if c < 28.0 && invert_grey => {
                    let v = 255.0 * (0.94 - l * 0.6);
                    [v, v, v]
                }
                // Anything else keeps its own colour; dark parts are lifted so
                // they read on the dark tile (Grounded's red ant, Vesktop's
                // maroon outline), keeping their order of brightness.
                _ => {
                    let lifted = 0.24 + 0.55 * l;
                    if lifted > l { with_luma(src_px, lifted) } else { *src_px }
                }
            }
        }
        Style::Clear => {
            // iOS 26 Clear draws the glyph white in both light and dark, its
            // secondary parts in lighter greys; the range is wide enough that
            // drawn detail (an outline, Spotify's stripes) still separates.
            let v = 255.0 * (0.56 + 0.44 * tone);
            [v, v, v]
        }
        Style::Tinted => {
            if dark {
                let bright = with_luma(tint, 0.62_f64.max(luma(tint)).min(0.85));
                mix(&with_luma(tint, 0.28), &bright, 0.35 + 0.65 * tone)
            } else {
                mix(&mix(tint, &[255.0; 3], 0.55), &[255.0; 3], 0.4 + 0.6 * tone)
            }
        }
    }
}

/// One app icon in `style`; `dark` picks the style's dark-mode form.
pub fn restyle(src: &Img, style: Style, dark: bool, tint: Rgb) -> Img {
    let parts = decompose(src, true);
    let mask = &parts.mask;
    if style == Style::Dark && parts.backdrop.is_none() && !parts.edge_cutout {
        // a picture or a shaped logo has no tile colour to darken: as it is
        return src.clone();
    }

    // The tile.
    let mut out = match style {
        Style::Dark => shadow(1.0),
        Style::Clear => shadow(0.45),
        Style::Tinted => shadow(if dark { 1.0 } else { 0.8 }),
    };
    let tile = match style {
        Style::Dark => fill_tile(mask, &tile_rows(&DARK_TOP, &DARK_BOT, DARK_HL, DARK_HL_SPAN), &|_| 1.0),
        Style::Clear => {
            // Light glass only frosts what is behind it; dark glass dims it.
            let (top, bot) = if dark { ([40.0, 40.0, 44.0], [18.0, 18.0, 22.0]) } else { ([255.0; 3], [242.0, 244.0, 248.0]) };
            let (at, ab) = if dark { (0.52, 0.64) } else { (0.34, 0.24) };
            fill_tile(mask, &tile_rows(&top, &bot, 0.0, 1.0), &|y| {
                let t = ((y as f64 - MARGIN as f64) / TILE as f64).clamp(0.0, 1.0);
                at + (ab - at) * t
            })
        }
        Style::Tinted => {
            let rows = if dark {
                tile_rows(&mix(&DARK_TOP, &tint, 0.10), &mix(&DARK_BOT, &tint, 0.06), DARK_HL, DARK_HL_SPAN)
            } else {
                tile_rows(&scale(&tint, 0.74), &scale(&tint, 0.50), 0.06, 0.6)
            };
            fill_tile(mask, &rows, &|_| 1.0)
        }
    };
    alpha_composite(&mut out, &tile, 0, 0);

    // The glyph: by layer when it has them, else pixel by pixel.
    let layered = parts.layers.as_ref().map(|gl| {
        let ranks = gl.ranks();
        let lumas: Vec<f64> = gl.centres.iter().map(luma).collect();
        let (lo, hi) = lumas.iter().fold((1.0f64, 0.0f64), |(a, b), &l| (a.min(l), b.max(l)));
        // When the glyph already carries the brand's hue in a layer of its own
        // (Vesktop's pink bubble), its white parts stay white.
        let carries_brand = parts.backdrop.is_some_and(|bg| (0..gl.centres.len()).any(|k| {
            let c = &gl.centres[k];
            !whitish(c) && chroma(c) > 40.0 && gl.area[k] > 0.15 && hue_gap(c, &bg) < 25.0
        }));
        let brand_layer = if carries_brand { None } else {
            (0..gl.centres.len()).filter(|&k| whitish(&gl.centres[k]))
                .max_by(|&a, &b| gl.area[a].total_cmp(&gl.area[b]))
        };
        let colours: Vec<Rgb> = gl.centres.iter().zip(&ranks).map(|(centre, &rank)| match style {
            Style::Dark => {
                let tone = if hi - lo < 0.12 { 1.0 } else { (luma(centre) - lo) / (hi - lo) };
                let k = gl.centres.iter().position(|c| c == centre).unwrap_or(0);
                if Some(k) != brand_layer && whitish(centre) {
                    // Only one light layer takes the brand colour; the others
                    // stay white, so Vesktop's letters stand off their bubble.
                    return [255.0 * (0.82 + 0.16 * tone); 3];
                }
                let styled = glyph_colour(style, dark, &tint, centre, tone, parts.backdrop.as_ref(), parts.invert_grey);
                if luma(centre) < 0.4 {
                    // A dark layer is lightened only where it meets the dark
                    // tile; inside the glyph (Spotify's stripes) it already
                    // reads against the art around it and stays as drawn.
                    let k = gl.centres.iter().position(|c| c == centre).unwrap_or(0);
                    mix(centre, &styled, smoothstep(0.1, 0.45, gl.exposure[k]))
                } else {
                    styled
                }
            }
            _ => glyph_colour(style, dark, &tint, centre, rank, parts.backdrop.as_ref(), parts.invert_grey),
        }).collect();
        (gl, ranks, colours)
    });
    let mut glyph = Img::new(C, C);
    for y in 0..C {
        for x in 0..C {
            let i = y * C + x;
            let m = mask.at(x, y) as f64 / 255.0;
            let w = parts.weight[i] * m;
            if w <= 0.0 {
                continue;
            }
            let tone = if style == Style::Clear { parts.prominence[i] } else { parts.tone[i] };
            // A picture cut from its flat backdrop keeps its own colours in Dark.
            let c = if let Some((gl, ranks, colours)) = &layered {
                let shade = gl.shade[i] as f64;
                match style {
                    // Clear and Tinted are one tone ramp: blend the rank, add
                    // a little of the drawn shading, then colour it.
                    Style::Clear | Style::Tinted => {
                        let t = (gl.blend_scalar(i, ranks) + 0.4 * shade).clamp(0.0, 1.0);
                        glyph_colour(style, dark, &tint, &src.rgb(x, y), t, parts.backdrop.as_ref(), parts.invert_grey)
                    }
                    Style::Dark => {
                        let c = gl.blend(i, colours);
                        with_luma(&c, (luma(&c) + 0.5 * shade).clamp(0.02, 1.0))
                    }
                }
            } else if style == Style::Dark && parts.edge_cutout { parts.despilled.rgb(x, y) } else { glyph_colour(style, dark, &tint, &parts.despilled.rgb(x, y), tone, parts.backdrop.as_ref(), parts.invert_grey) };
            glyph.set_rgb(x, y, &c);
            let o = glyph.idx(x, y) + 3;
            glyph.p[o] = to_byte(255.0 * w);
        }
    }
    if style == Style::Tinted && dark && (parts.edge_cutout || parts.full_bleed) {
        // Keep a margin around cutout artwork. Full pictures need more room
        // so their own backdrop does not read as the tile itself.
        let extent = if parts.edge_cutout { C * 5 / 6 } else { TILE * 3 / 4 };
        let mut inset = Img::new(C, C);
        let offset = ((C - extent) / 2) as isize;
        alpha_composite(&mut inset, &resized(&glyph, extent, extent), offset, offset);
        glyph = inset;
    }
    {
        let mut cover = Plane::new(C, C);
        for i in 0..C * C {
            cover.p[i] = glyph.p[i * 4 + 3];
        }
        // A white glyph on light glass reads by its shadow alone.
        let strength = if style == Style::Clear && !dark { look::GLYPH_SHADOW_DARK * 1.2 } else if dark || style == Style::Dark { look::GLYPH_SHADOW_DARK } else { look::GLYPH_SHADOW_LIGHT };
        alpha_composite(&mut out, &look::glyph_shadow(&cover, strength), 0, 0);
    }
    alpha_composite(&mut out, &glyph, 0, 0);

    // The glass.
    let l = layers();
    match style {
        Style::Clear => {
            alpha_composite(&mut out, &rim_layer(mask, if dark { 0.55 } else { 0.85 }), 0, 0);
            alpha_composite(&mut out, &glass_edge(mask, if dark { 0.30 } else { 0.75 }, if dark { 0.10 } else { 0.35 }), 0, 0);
        }
        Style::Tinted if !dark => {
            alpha_composite(&mut out, &l.brand_edge[0], 0, 0);
        }
        _ => alpha_composite(&mut out, &l.rim_glow, 0, 0),
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn icon(tile: [u8; 3], glyph: [u8; 3]) -> Img {
        let l = layers();
        let mut img = Img::new(C, C);
        for y in 0..C {
            for x in 0..C {
                let i = img.idx(x, y);
                let in_glyph = (200..312).contains(&x) && (200..312).contains(&y);
                let c = if in_glyph { glyph } else { tile };
                img.p[i..i + 3].copy_from_slice(&c);
                img.p[i + 3] = l.mask.at(x, y);
            }
        }
        img
    }

    #[test]
    fn dark_style_takes_brand_colour_into_white_glyph() {
        let out = restyle(&icon([40, 200, 80], [255, 255, 255]), Style::Dark, true, [0.0; 3]);
        let tile = out.rgb(100, 400);
        assert!(luma(&tile) < 0.2, "tile {tile:?}");
        let g = out.rgb(256, 256);
        assert!(g[1] > g[0] + 60.0, "glyph keeps the brand green {g:?}");
    }

    #[test]
    fn clear_style_is_translucent_with_one_tone_glyph() {
        let out = restyle(&icon([220, 40, 40], [255, 255, 255]), Style::Clear, true, [0.0; 3]);
        let a = out.alpha(100, 100);
        assert!(a > 60 && a < 200, "glass alpha {a}");
        let g = out.rgb(256, 256);
        assert!(chroma(&g) < 4.0 && luma(&g) > 0.9, "white glyph {g:?}");
    }

    #[test]
    fn dark_style_keeps_a_dark_coloured_glyph_in_its_own_hue() {
        // Grounded 2: a dark red ant on parchment must not turn parchment.
        let out = restyle(&icon([232, 227, 191], [130, 30, 10]), Style::Dark, true, [0.0; 3]);
        let g = out.rgb(256, 256);
        assert!(g[0] > g[1] + 80.0 && g[0] > g[2] + 80.0, "red glyph {g:?}");
        assert!(luma(&g) > 0.3, "lifted to read on the dark tile {g:?}");
    }

    #[test]
    fn dark_keeps_black_detail_inside_a_coloured_glyph() {
        // Spotify: black stripes lie inside the green disc, not on the tile.
        let mut src = icon([250, 250, 250], [30, 215, 96]);
        for y in [230usize, 260, 290] {
            for yy in y..y + 10 {
                for x in 215..297 {
                    src.set_rgb(x, yy, &[0.0; 3]);
                }
            }
        }
        let out = restyle(&src, Style::Dark, true, [0.0; 3]);
        assert!(luma(&out.rgb(256, 264)) < 0.12, "stripe stays black {:?}", out.rgb(256, 264));
        let disc = out.rgb(256, 215);
        assert!(disc[1] > disc[0] + 80.0, "disc stays green {disc:?}");
    }

    #[test]
    fn clear_gives_each_layer_its_own_grey() {
        let mut src = icon([220, 40, 40], [255, 255, 255]);
        for y in 240..272 {
            for x in 240..272 {
                src.set_rgb(x, y, &[90.0, 20.0, 40.0]);
            }
        }
        let out = restyle(&src, Style::Clear, true, [0.0; 3]);
        let (main, detail) = (luma(&out.rgb(215, 215)), luma(&out.rgb(256, 256)));
        assert!(main > 0.9 && detail < main - 0.25, "main {main} detail {detail}");
    }

    #[test]
    fn clear_light_draws_a_white_glyph() {
        let out = restyle(&icon([220, 40, 40], [255, 255, 255]), Style::Clear, false, [0.0; 3]);
        let g = out.rgb(256, 256);
        assert!(chroma(&g) < 4.0 && luma(&g) > 0.9, "white glyph {g:?}");
        assert!(out.alpha(100, 100) < 140, "light glass stays translucent");
    }

    #[test]
    fn baked_drop_shadow_is_not_glyph() {
        let mut src = icon([60, 160, 40], [250; 3]);
        for y in 312..340 {
            for x in 210..322 {
                // a soft translucent black shadow under the glyph
                src.set_rgb(x, y, &[48.0, 128.0, 32.0]);
            }
        }
        let out = restyle(&src, Style::Dark, true, [0.0; 3]);
        assert!(luma(&out.rgb(266, 326)) < 0.2, "shadow stays tile: {:?}", out.rgb(266, 326));
    }

    #[test]
    fn tinted_light_sits_on_the_tint() {
        let tint = [10.0, 132.0, 255.0];
        let out = restyle(&icon([250, 250, 250], [20, 20, 20]), Style::Tinted, false, tint);
        let tile = out.rgb(256, 120);
        assert!(tile[2] > tile[0] + 80.0, "blue tile {tile:?}");
        let g = out.rgb(256, 256);
        assert!(luma(&g) > 0.8, "light glyph {g:?}");
    }

    #[test]
    fn tinted_dark_separates_glyph_touching_tile_edge() {
        let mut src = icon([8, 82, 117], [240, 240, 240]);
        // A large logo reaches the lower left edge, contaminating the first
        // background fit in the same way as Steam's connecting arm.
        for y in 340..480 {
            for x in 32..180 {
                src.set_rgb(x, y, &[240.0; 3]);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        let bg = out.rgb(380, 256);
        assert!(luma(&bg) < 0.2, "background must stay dark: {bg:?}");
        let glyph = out.rgb(256, 256);
        assert!(luma(&glyph) > luma(&bg) + 0.3, "glyph must remain distinct");
    }

    #[test]
    fn tinted_dark_does_not_recolour_a_baked_black_shadow() {
        let mut src = icon([90, 178, 45], [245; 3]);
        for y in 210..300 {
            for x in 123..169 {
                src.set_rgb(x, y, &[68.0, 135.0, 34.0]);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        assert!(luma(&out.rgb(146, 256)) < 0.2, "shadow blends into the tile");
        assert!(luma(&out.rgb(256, 256)) > 0.4, "main glyph stays bright");
    }

    #[test]
    fn tinted_dark_removes_flat_background_around_a_portrait() {
        let mut src = icon([246, 229, 5], [246, 229, 5]);
        for y in MARGIN..MARGIN + TILE {
            for x in 170..MARGIN + TILE {
                // A textured subject takes up most of the edge, like a
                // portrait with the top of the head and shoulders cropped.
                let value = if (x / 16 + y / 16) % 2 == 0 { 210.0 } else { 70.0 };
                src.set_rgb(x, y, &[value, value * 0.7, value]);
            }
        }
        for y in 240..272 {
            for x in 280..312 {
                // The same yellow inside the portrait belongs to the subject.
                src.set_rgb(x, y, &[246.0, 229.0, 5.0]);
            }
        }

        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        let background = luma(&out.rgb(118, 256));
        assert!(background < 0.2, "edge-connected background: {background}");
        assert!(luma(&out.rgb(296, 256)) > background + 0.2, "isolated detail remains");
        assert!(luma(&out.rgb(390, 256)) > background + 0.2, "portrait remains visible");
        assert!(luma(&out.rgb(466, 256)) < 0.2, "portrait has room at the edge");
    }

    #[test]
    fn tinted_dark_drops_the_original_rim_from_a_cutout() {
        let mut src = icon([246, 229, 5], [245; 3]);
        for y in MARGIN..MARGIN + TILE {
            for x in 170..MARGIN + TILE {
                let value = if (x / 16 + y / 16) % 2 == 0 { 210.0 } else { 70.0 };
                src.set_rgb(x, y, &[value, value * 0.7, value]);
            }
        }
        for y in 200..310 {
            for x in MARGIN..MARGIN + 8 {
                src.set_rgb(x, y, &[235.0; 3]);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        assert!(luma(&out.rgb(73, 256)) < 0.2, "the original rim must not be tinted");
        assert!(luma(&out.rgb(350, 256)) > 0.35, "subject retains its detail");
    }

    #[test]
    fn tinted_dark_separates_neutral_backdrop_from_large_saturated_mark() {
        let mut src = icon([52, 52, 54], [52, 52, 54]);
        for y in MARGIN..MARGIN + TILE {
            for x in 170..MARGIN + TILE {
                let green = if (x / 16 + y / 16) % 2 == 0 { 130.0 } else { 45.0 };
                src.set_rgb(x, y, &[255.0, green, 8.0]);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        assert!(luma(&out.rgb(153, 256)) < 0.2, "dark backing gets removed");
        assert!(luma(&out.rgb(360, 256)) > 0.34, "the coloured mark remains visible");
    }

    #[test]
    fn tinted_dark_separates_neutral_gradient_from_saturated_swirl() {
        let mut src = icon([52, 52, 54], [52, 52, 54]);
        for y in MARGIN..MARGIN + TILE {
            let t = (y - MARGIN) as f64 / TILE as f64;
            for x in MARGIN..MARGIN + TILE {
                let colour = if (x > C / 2) == (y > C / 2) {
                    [255.0, 139.0 - 100.0 * t, 9.0]
                } else {
                    let gray = 75.0 - 48.0 * t;
                    [gray, gray, gray + 2.0]
                };
                src.set_rgb(x, y, &colour);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        assert!(luma(&out.rgb(320, 170)) < 0.27, "upper backing gets removed");
        assert!(luma(&out.rgb(150, 350)) < 0.2, "lower backing gets removed");
        assert!(luma(&out.rgb(145, 175)) > 0.4, "the mark stays visible");
    }

    #[test]
    fn tinted_dark_removes_a_vertical_gradient_from_a_textured_icon() {
        let mut src = icon([0; 3], [0; 3]);
        for y in MARGIN..MARGIN + TILE {
            let t = (y - MARGIN) as f64 / TILE as f64;
            for x in MARGIN..MARGIN + TILE {
                let subject = y > 120 && x > 140 && (y > 270 || x < 395);
                let lum = if (x / 8 + y / 8) % 2 == 0 { 235.0 } else { 35.0 };
                let color = if subject {
                    [lum; 3]
                } else {
                    [171.0 - 70.0 * t, 146.0 - 115.0 * t, 245.0]
                };
                src.set_rgb(x, y, &color);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        assert!(luma(&out.rgb(120, 370)) < 0.2, "gradient at the bottom is removed");
        assert!(luma(&out.rgb(256, 256)) > 0.4, "subject remains visible");
    }

    #[test]
    fn tinted_dark_frames_full_bleed_art_when_it_has_no_separable_backdrop() {
        let mut src = Img::new(C, C);
        for y in 0..C {
            for x in 0..C {
                let offset = src.idx(x, y);
                let value = if (x / 16 + y / 16) % 2 == 0 { 245 } else { 60 };
                src.p[offset..offset + 4].copy_from_slice(&[value, value, value, 255]);
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        let border = luma(&out.rgb(MARGIN + 12, C / 2));
        let art = luma(&out.rgb(C / 2, C / 2));
        assert!(border < 0.2, "dark tile visible around the artwork: {border}");
        assert!(art > border + 0.15, "artwork is still visible: {art}");
    }

    #[test]
    fn tinted_dark_keeps_background_dark_with_large_corner_badge() {
        let mut src = icon([255; 3], [180, 60, 200]);
        // A dark settings badge overlaps the lower right tile edge, as on
        // the volume control icon. Most of the tile background is still white.
        for y in MARGIN..MARGIN + TILE {
            for x in MARGIN..MARGIN + TILE {
                let distance = ((x as f64 - 390.0).powi(2) + (y as f64 - 390.0).powi(2)).sqrt();
                if distance < 140.0 {
                    src.set_rgb(x, y, &[40.0; 3]);
                }
            }
        }
        let out = restyle(&src, Style::Tinted, true, [10.0, 132.0, 255.0]);
        let bg = out.rgb(120, 256);
        assert!(luma(&bg) < 0.2, "background must stay dark: {bg:?}");
        assert!(luma(&out.rgb(256, 256)) > luma(&bg) + 0.2);
    }
}

