//! Pure-Rust GPU blur kernel builders (bilinear-paired Gaussian, Vogel-disk Bokeh, Dual Kawase mip planner).

pub const MAX_GAUSSIAN_PAIRS: usize = 128;
pub const MAX_BOKEH_TAPS: usize = 64;
pub const MAX_KAWASE_LEVELS: usize = 9;

/// C-ABI compatible bilinear-paired Gaussian 1D kernel.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct GaussianKernel {
    pub center_weight: f32,
    pub pair_count: i32,
    pub offsets: [f32; MAX_GAUSSIAN_PAIRS],
    pub weights: [f32; MAX_GAUSSIAN_PAIRS],
}

impl Default for GaussianKernel {
    fn default() -> Self {
        Self {
            center_weight: 1.0,
            pair_count: 0,
            offsets: [0.0; MAX_GAUSSIAN_PAIRS],
            weights: [0.0; MAX_GAUSSIAN_PAIRS],
        }
    }
}

/// Builds a normalized bilinear-paired 1D Gaussian kernel with fractional support edge coverage.
pub fn build_gaussian_kernel(sigma: f32, quality: i32) -> GaussianKernel {
    let mut k = GaussianKernel::default();
    let s = if sigma.is_finite() {
        sigma.clamp(0.05, 160.0)
    } else {
        0.05
    };
    let pair_limit = if quality <= 0 {
        32usize
    } else if quality == 1 {
        64usize
    } else {
        MAX_GAUSSIAN_PAIRS
    };

    let requested_support = s * 3.0;
    let support = (requested_support.ceil() as usize).clamp(1, pair_limit * 2);
    let whole_support = requested_support.floor() as usize;
    let fractional_edge = (requested_support - whole_support as f32).clamp(0.0, 1.0);
    let denom = 2.0 * s * s;

    let raw_weight = |dist: usize| -> f32 {
        let coverage = if dist > whole_support {
            fractional_edge
        } else {
            1.0
        };
        let d = dist as f32;
        (-(d * d) / denom).exp() * coverage
    };

    let mut total = 1.0_f32;
    let mut dist = 1usize;
    let mut count = 0usize;
    while dist <= support && count < pair_limit {
        let first = raw_weight(dist);
        let second = if dist < support {
            raw_weight(dist + 1)
        } else {
            0.0
        };
        let combined = first + second;
        if combined > 0.0 {
            let offset = (dist as f32 * first + (dist + 1) as f32 * second) / combined;
            k.offsets[count] = offset;
            k.weights[count] = combined;
            total += 2.0 * combined;
            count += 1;
        }
        dist += 2;
    }

    k.pair_count = count as i32;
    k.center_weight = 1.0 / total;
    for w in k.weights.iter_mut().take(count) {
        *w /= total;
    }
    k
}

/// C-ABI compatible Vogel/golden-angle spiral disk tap layout for Cinema Bokeh.
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct BokehTapSet {
    pub sample_count: i32,
    pub packed_offsets: [f32; MAX_BOKEH_TAPS * 2],
}

impl Default for BokehTapSet {
    fn default() -> Self {
        Self {
            sample_count: 0,
            packed_offsets: [0.0; MAX_BOKEH_TAPS * 2],
        }
    }
}

pub fn build_bokeh_taps(quality: i32) -> BokehTapSet {
    const GOLDEN_ANGLE: f32 = 2.399_963_1;
    let count = if quality <= 0 {
        16usize
    } else if quality == 1 {
        32usize
    } else {
        MAX_BOKEH_TAPS
    };
    let mut set = BokehTapSet {
        sample_count: count as i32,
        packed_offsets: [0.0; MAX_BOKEH_TAPS * 2],
    };
    for i in 0..count {
        let dist = ((i as f32 + 0.5) / count as f32).sqrt();
        let angle = i as f32 * GOLDEN_ANGLE;
        set.packed_offsets[i * 2] = angle.cos() * dist;
        set.packed_offsets[i * 2 + 1] = angle.sin() * dist;
    }
    set
}

/// C-ABI compatible Dual Kawase mip chain execution plan with continuous fractional blending.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct KawasePlan {
    pub level_count: i32,
    pub last_divisor: i32,
    pub has_residual: bool,
    pub residual_divisor: i32,
    pub mix_ratio: f32,
    pub widths: [u32; MAX_KAWASE_LEVELS],
    pub heights: [u32; MAX_KAWASE_LEVELS],
}

pub fn plan_dual_kawase(radius: f32, quality: i32, width: u32, height: u32) -> KawasePlan {
    let mut plan = KawasePlan::default();
    let extent = if radius.is_finite() {
        radius.clamp(0.0, 512.0)
    } else {
        0.0
    };
    let max_levels = if quality <= 0 {
        7usize
    } else if quality == 1 {
        8usize
    } else {
        MAX_KAWASE_LEVELS
    };
    let w = width.max(1);
    let h = height.max(1);

    let mut last_div = 1u32;
    let mut count = 0usize;
    let mut downsampled = false;
    let mut div = 2u32;

    while (div as f32) <= extent && count < max_levels {
        let lw = (w / div).max(1);
        let lh = (h / div).max(1);
        plan.widths[count] = lw;
        plan.heights[count] = lh;
        count += 1;
        last_div = div;
        downsampled = true;
        if lw == 1 && lh == 1 {
            break;
        }
        div = div.saturating_mul(2);
    }

    let residual = if downsampled {
        (extent - last_div as f32).max(0.0)
    } else {
        extent
    };

    plan.level_count = count as i32;
    plan.last_divisor = last_div as i32;

    if residual > 0.001 && count < max_levels {
        let next_div = last_div.saturating_mul(2);
        let span = (next_div - last_div).max(1) as f32;
        plan.has_residual = true;
        plan.residual_divisor = next_div as i32;
        plan.mix_ratio = (residual / span).clamp(0.0, 1.0);
        plan.widths[count] = (w / next_div).max(1);
        plan.heights[count] = (h / next_div).max(1);
    }

    plan
}
