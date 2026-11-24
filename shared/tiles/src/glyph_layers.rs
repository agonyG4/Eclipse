//! A glyph taken apart into its colour layers, the way Icon Composer keeps an
//! icon's foreground as separate groups: Vesktop's bubble, letters and
//! outline; Spotify's disc and stripes. Styles then paint each layer as one
//! colour, so shapes stay distinct and fills stay clean, instead of mapping
//! every pixel's brightness on its own.
//!
//! Layers are found by k-means over the glyph's colours (at most four),
//! merged while two are alike, and every pixel belongs to them softly, so
//! antialiased boundaries and gradients blend instead of banding. Art that
//! does not reduce to a few flat colours (a photo, an engraving) has no
//! layers and keeps the per-pixel path.

use crate::fit::Field;
use crate::look::C;
use crate::raster::{Img, Rgb, luma};

pub const MAX_LAYERS: usize = 4;

pub struct GlyphLayers {
    /// each layer's colour
    pub centres: Vec<Rgb>,
    /// each layer's share of the glyph, 0..1
    pub area: Vec<f64>,
    /// per pixel: how much it belongs to each layer (sums to 1 on the glyph)
    pub member: Vec<[f32; MAX_LAYERS]>,
    /// per pixel: its own luma minus the luma its layers predict, so a
    /// layer can keep a hint of the shading drawn into it
    pub shade: Vec<f32>,
    /// per layer, 0..1: how much of its outline meets the tile rather than
    /// other layers. Spotify's stripes lie inside the disc (0); an outline
    /// around the whole glyph meets the tile (high).
    pub exposure: Vec<f64>,
}

fn dist2(a: &Rgb, b: &Rgb) -> f64 {
    (a[0] - b[0]).powi(2) + (a[1] - b[1]).powi(2) + (a[2] - b[2]).powi(2)
}

/// The colour a pixel would have without the backdrop blended into its
/// antialiased edge.
fn unblended(src: &Img, field: Option<&Field>, w: f64, x: usize, y: usize) -> Rgb {
    let px = src.rgb(x, y);
    match field {
        Some(f) if w > 0.15 && w < 0.98 => {
            let bg = f.get(x, y);
            std::array::from_fn(|c| ((px[c] - (1.0 - w) * bg[c]) / w).clamp(0.0, 255.0))
        }
        _ => px,
    }
}

/// Merge distance between two layer colours (Euclidean RGB).
const MERGE: f64 = 70.0;
/// Mean distance of glyph pixels to their layer above which the art is a
/// picture rather than a few flat colours.
const PICTURE: f64 = 24.0;
/// Softness of membership: pixels this far from two layers belong to both.
const SIGMA: f64 = 16.0;

pub fn segment(src: &Img, weight: &[f64], field: Option<&Field>) -> Option<GlyphLayers> {
    let n = C * C;
    let mut colour = vec![[0.0; 3]; n];
    let mut pts: Vec<(Rgb, f64)> = Vec::new();
    for y in 0..C {
        for x in 0..C {
            let i = y * C + x;
            if weight[i] <= 0.0 {
                continue;
            }
            colour[i] = unblended(src, field, weight[i], x, y);
            if weight[i] > 0.6 && (x + y) % 2 == 0 {
                pts.push((colour[i], weight[i]));
            }
        }
    }
    if pts.len() < 200 {
        return None;
    }
    let total: f64 = pts.iter().map(|p| p.1).sum();

    // Farthest-point seeds from the mean, then Lloyd iterations.
    let mean: Rgb = std::array::from_fn(|c| pts.iter().map(|p| p.0[c] * p.1).sum::<f64>() / total);
    let mut centres = vec![pts.iter().min_by(|a, b| dist2(&a.0, &mean).total_cmp(&dist2(&b.0, &mean)))?.0];
    while centres.len() < MAX_LAYERS {
        let far = pts.iter()
            .map(|p| (centres.iter().map(|c| dist2(&p.0, c)).fold(f64::MAX, f64::min), p.0))
            .max_by(|a, b| a.0.total_cmp(&b.0))?;
        if far.0 < MERGE * MERGE {
            break;
        }
        centres.push(far.1);
    }
    let nearest = |c: &Rgb, centres: &[Rgb]| {
        (0..centres.len()).min_by(|&a, &b| dist2(c, &centres[a]).total_cmp(&dist2(c, &centres[b]))).unwrap()
    };
    let mut area = vec![0.0; centres.len()];
    for _ in 0..10 {
        let mut sum = vec![[0.0; 3]; centres.len()];
        area = vec![0.0; centres.len()];
        for (c, w) in &pts {
            let k = nearest(c, &centres);
            area[k] += w;
            for ch in 0..3 {
                sum[k][ch] += c[ch] * w;
            }
        }
        for k in 0..centres.len() {
            if area[k] > 0.0 {
                centres[k] = std::array::from_fn(|ch| sum[k][ch] / area[k]);
            }
        }
    }

    // Merge alike layers and fold slivers (edge fringes) into their nearest.
    loop {
        let mut best: Option<(usize, usize, f64)> = None;
        for a in 0..centres.len() {
            for b in a + 1..centres.len() {
                let d = dist2(&centres[a], &centres[b]).sqrt();
                let tiny = area[a].min(area[b]) < 0.03 * total;
                if (d < MERGE || tiny) && best.is_none_or(|(_, _, bd)| d < bd) {
                    best = Some((a, b, d));
                }
            }
        }
        let Some((a, b, _)) = best else { break };
        let (wa, wb) = (area[a], area[b]);
        if wa + wb > 0.0 {
            centres[a] = std::array::from_fn(|ch| (centres[a][ch] * wa + centres[b][ch] * wb) / (wa + wb));
        }
        area[a] += wb;
        centres.remove(b);
        area.remove(b);
    }
    let area: Vec<f64> = area.iter().map(|a| a / total).collect();

    let residual = pts.iter()
        .map(|(c, w)| centres.iter().map(|k| dist2(c, k)).fold(f64::MAX, f64::min).sqrt() * w)
        .sum::<f64>() / total;
    if residual > PICTURE {
        return None;
    }

    let mut member = vec![[0.0f32; MAX_LAYERS]; n];
    let mut shade = vec![0.0f32; n];
    for i in 0..n {
        if weight[i] <= 0.0 {
            continue;
        }
        let c = &colour[i];
        let d0 = centres.iter().map(|k| dist2(c, k)).fold(f64::MAX, f64::min);
        let mut m = [0.0f64; MAX_LAYERS];
        let mut s = 0.0;
        for (k, centre) in centres.iter().enumerate() {
            // relative to the nearest layer, so far pixels still pick one
            m[k] = (-(dist2(c, centre) - d0) / (2.0 * SIGMA * SIGMA)).exp();
            s += m[k];
        }
        let mut expected = 0.0;
        for k in 0..centres.len() {
            m[k] /= s;
            member[i][k] = m[k] as f32;
            expected += m[k] * luma(&centres[k]);
        }
        shade[i] = (luma(c) - expected).clamp(-0.25, 0.25) as f32;
    }
    // Exposure: walk each layer's edge pixels and look a few pixels out.
    let mut tile_hits = vec![0.0; centres.len()];
    let mut edge_hits = vec![0.0; centres.len()];
    let owner = |i: usize, member: &[[f32; MAX_LAYERS]]| {
        (0..centres.len()).max_by(|&a, &b| member[i][a].total_cmp(&member[i][b])).unwrap()
    };
    const R: isize = 4;
    for y in (R as usize..C - R as usize).step_by(2) {
        for x in (R as usize..C - R as usize).step_by(2) {
            let i = y * C + x;
            if weight[i] <= 0.6 {
                continue;
            }
            let k = owner(i, &member);
            for (dx, dy) in [(R, 0), (-R, 0), (0, R), (0, -R)] {
                let j = (y as isize + dy) as usize * C + (x as isize + dx) as usize;
                if weight[j] < 0.3 {
                    tile_hits[k] += 1.0;
                    edge_hits[k] += 1.0;
                } else if owner(j, &member) != k {
                    edge_hits[k] += 1.0;
                }
            }
        }
    }
    let exposure = (0..centres.len()).map(|k| if edge_hits[k] > 0.0 { tile_hits[k] / edge_hits[k] } else { 1.0 }).collect();
    Some(GlyphLayers { centres, area, member, shade, exposure })
}

impl GlyphLayers {
    /// The largest layer.
    pub fn primary(&self) -> usize {
        (0..self.centres.len()).max_by(|&a, &b| self.area[a].total_cmp(&self.area[b])).unwrap_or(0)
    }

    /// Each layer's rank from 1 (the primary) down to 0 (the layer least like
    /// it in brightness), evenly spaced so every layer stays distinct.
    pub fn ranks(&self) -> Vec<f64> {
        let p = self.primary();
        let lp = luma(&self.centres[p]);
        let mut order: Vec<usize> = (0..self.centres.len()).collect();
        order.sort_by(|&a, &b| {
            let da = if a == p { -1.0 } else { (luma(&self.centres[a]) - lp).abs() };
            let db = if b == p { -1.0 } else { (luma(&self.centres[b]) - lp).abs() };
            da.total_cmp(&db)
        });
        let mut rank = vec![1.0; self.centres.len()];
        let steps = (order.len() - 1).max(1) as f64;
        for (pos, &k) in order.iter().enumerate() {
            rank[k] = 1.0 - pos as f64 / steps;
        }
        rank
    }

    /// `per_layer` blended by pixel `i`'s membership.
    pub fn blend(&self, i: usize, per_layer: &[Rgb]) -> Rgb {
        let m = &self.member[i];
        let mut out = [0.0; 3];
        for (k, c) in per_layer.iter().enumerate() {
            for ch in 0..3 {
                out[ch] += c[ch] * m[k] as f64;
            }
        }
        out
    }

    pub fn blend_scalar(&self, i: usize, per_layer: &[f64]) -> f64 {
        per_layer.iter().enumerate().map(|(k, v)| v * self.member[i][k] as f64).sum()
    }
}
