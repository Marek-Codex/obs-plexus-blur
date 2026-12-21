//! Pure-Rust core math & preset library for OBS Plexus Blur.

pub mod kernel;
pub mod presets;

pub use kernel::{
    build_bokeh_taps, build_gaussian_kernel, plan_dual_kawase, BokehTapSet, GaussianKernel,
    KawasePlan, MAX_BOKEH_TAPS, MAX_GAUSSIAN_PAIRS, MAX_KAWASE_LEVELS,
};
pub use presets::{get_preset, preset_count, BlurPreset, PRESETS};

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn gaussian_kernel_normalizes_across_radii_and_qualities() {
        for q in 0..=2 {
            for sigma in [0.05_f32, 0.5, 1.5, 4.0, 12.0, 28.0, 60.0, 80.0] {
                let k = build_gaussian_kernel(sigma, q);
                let mut sum = k.center_weight;
                for i in 0..(k.pair_count as usize) {
                    assert!(k.weights[i] >= 0.0 && k.weights[i].is_finite());
                    assert!(k.offsets[i] > 0.0 && k.offsets[i].is_finite());
                    if i > 0 {
                        assert!(k.offsets[i] > k.offsets[i - 1], "offsets must be monotonic");
                    }
                    sum += 2.0 * k.weights[i];
                }
                assert!(
                    (sum - 1.0).abs() < 1e-4,
                    "kernel not normalized (q={q}, sigma={sigma}, sum={sum})"
                );
            }
        }
    }

    #[test]
    fn gaussian_kernel_respects_quality_pair_limits() {
        assert!(build_gaussian_kernel(100.0, 0).pair_count <= 32);
        assert!(build_gaussian_kernel(100.0, 1).pair_count <= 64);
        assert!(build_gaussian_kernel(100.0, 2).pair_count <= MAX_GAUSSIAN_PAIRS as i32);
    }

    #[test]
    fn gaussian_kernel_handles_nan_and_negative_sigma() {
        let k_nan = build_gaussian_kernel(f32::NAN, 1);
        let k_neg = build_gaussian_kernel(-5.0, 1);
        assert!(k_nan.center_weight > 0.99);
        assert!(k_neg.center_weight > 0.99);
    }

    #[test]
    fn bokeh_vogel_disk_taps_are_bounded_and_symmetric() {
        for (q, expected) in [(0, 16), (1, 32), (2, 64)] {
            let taps = build_bokeh_taps(q);
            assert_eq!(taps.sample_count, expected);
            let mut sx = 0.0_f32;
            let mut sy = 0.0_f32;
            for i in 0..(expected as usize) {
                let x = taps.packed_offsets[i * 2];
                let y = taps.packed_offsets[i * 2 + 1];
                let r = (x * x + y * y).sqrt();
                assert!(r > 0.0 && r <= 1.001, "bokeh tap outside unit disk: {r}");
                sx += x;
                sy += y;
            }
            let mean_r = ((sx / expected as f32).powi(2) + (sy / expected as f32).powi(2)).sqrt();
            assert!(mean_r < 0.08, "bokeh disk biased: {mean_r}");
        }
    }

    #[test]
    fn dual_kawase_plan_is_continuous_and_respects_tiny_frames() {
        let p_low = plan_dual_kawase(0.5, 1, 1920, 1080);
        assert_eq!(p_low.level_count, 0);
        assert!(p_low.has_residual);
        assert!((p_low.mix_ratio - 0.5).abs() < 1e-4);

        let p_exact = plan_dual_kawase(16.0, 1, 1920, 1080);
        assert_eq!(p_exact.last_divisor, 16);
        assert!(!p_exact.has_residual);

        let p_mid = plan_dual_kawase(24.0, 1, 1920, 1080);
        assert_eq!(p_mid.last_divisor, 16);
        assert!(p_mid.has_residual);
        assert!((p_mid.mix_ratio - 0.5).abs() < 1e-4);

        // Tiny 4x4 frame must never allocate 0-size levels.
        let p_tiny = plan_dual_kawase(512.0, 2, 4, 4);
        assert!(p_tiny.level_count >= 1);
        for i in 0..(p_tiny.level_count as usize) {
            assert!(p_tiny.widths[i] >= 1 && p_tiny.heights[i] >= 1);
        }
    }

    #[test]
    fn all_nine_presets_are_distinct_and_within_limits() {
        assert_eq!(preset_count(), 9);
        let mut ids = std::collections::HashSet::new();
        for id in 1..=9u32 {
            let p = get_preset(id).expect("missing preset");
            assert!(ids.insert(p.id));
            assert!((0..=7).contains(&p.algorithm));
            assert!((0..=7).contains(&p.blur_type));
            assert!(p.radius >= 0.0 && p.radius <= 512.0);
            assert!((0..=2).contains(&p.quality));
            assert!((1..=5).contains(&p.passes));
            assert!((0.0..=100.0).contains(&p.glass_tint_opacity));
            assert!((0.0..=100.0).contains(&p.glass_grain));
            assert!((0.0..=100.0).contains(&p.glass_sheen));
            assert!((0.0..=100.0).contains(&p.mix));
            assert!((0..=3).contains(&p.blend_mode));
            assert!((0..=2).contains(&p.processing_scale));
            assert!((0..=1).contains(&p.edge_mode));
            assert!((0.0..=100.0).contains(&p.glass_prism));
        }
        assert!(get_preset(0).is_none());
        assert!(get_preset(99).is_none());
    }

    #[test]
    fn frosted_glass_preset_enables_mask_and_glass() {
        let p = get_preset(2).expect("frosted_glass preset");
        assert!(p.glass_enabled);
        assert_eq!(p.mask_type, 2); // Rounded Rectangle
        assert!(p.glass_border_width > 0.5);
    }

    #[test]
    fn cinema_bokeh_preset_uses_hex_aperture_and_boost() {
        let p = get_preset(3).expect("cinema_bokeh preset");
        assert_eq!(p.algorithm, 7);
        assert_eq!(p.aperture_blades, 6);
        assert!(p.bokeh_boost > 1.0);
        assert_eq!(p.processing_scale, 1);
    }

    #[test]
    fn dreamy_orton_glow_preset_config() {
        let p = get_preset(8).expect("dreamy_orton_glow preset");
        assert_eq!(p.blend_mode, 2);
        assert!(p.mix < 100.0);
        assert_eq!(p.processing_scale, 1);
    }

    #[test]
    fn prism_frosted_card_preset_config() {
        let p = get_preset(9).expect("prism_frosted_card preset");
        assert!(p.glass_enabled);
        assert!(p.glass_prism > 20.0);
        assert_eq!(p.mask_type, 2);
    }
}
