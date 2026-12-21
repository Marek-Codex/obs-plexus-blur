//! C ABI bridge exposing `blur-core` kernel builders, Kawase planner & presets.

use blur_core::{
    build_bokeh_taps, build_gaussian_kernel, get_preset, plan_dual_kawase, preset_count,
    BlurPreset, BokehTapSet, GaussianKernel, KawasePlan,
};
use std::ptr;

/// # Safety
/// `out` must be null or a valid writable pointer to `GaussianKernel`.
#[no_mangle]
pub unsafe extern "C" fn blur_build_gaussian_kernel(
    sigma: f32,
    quality: i32,
    out: *mut GaussianKernel,
) -> bool {
    if out.is_null() {
        return false;
    }
    let k = build_gaussian_kernel(sigma, quality);
    unsafe {
        ptr::write(out, k);
    }
    true
}

/// # Safety
/// `out` must be null or a valid writable pointer to `BokehTapSet`.
#[no_mangle]
pub unsafe extern "C" fn blur_build_bokeh_taps(quality: i32, out: *mut BokehTapSet) -> bool {
    if out.is_null() {
        return false;
    }
    let taps = build_bokeh_taps(quality);
    unsafe {
        ptr::write(out, taps);
    }
    true
}

/// # Safety
/// `out` must be null or a valid writable pointer to `KawasePlan`.
#[no_mangle]
pub unsafe extern "C" fn blur_plan_dual_kawase(
    radius: f32,
    quality: i32,
    width: u32,
    height: u32,
    out: *mut KawasePlan,
) -> bool {
    if out.is_null() {
        return false;
    }
    let plan = plan_dual_kawase(radius, quality, width, height);
    unsafe {
        ptr::write(out, plan);
    }
    true
}

#[no_mangle]
pub extern "C" fn blur_preset_count() -> u32 {
    preset_count() as u32
}

/// # Safety
/// `out` must be null or a valid writable pointer to `BlurPreset`.
#[no_mangle]
pub unsafe extern "C" fn blur_get_preset(id: u32, out: *mut BlurPreset) -> bool {
    if out.is_null() {
        return false;
    }
    match get_preset(id) {
        Some(p) => {
            unsafe {
                ptr::write(out, p);
            }
            true
        }
        None => false,
    }
}
