//! Device-removal diagnosis for the D3D12 backend: WHY a device was lost.
//!
//! Measured on a retail Series X: the application dies at the first frame of the
//! game world with "Parent device is lost", no validation error anywhere, and every
//! host call returning normally. Four guesses (viewport, shader loop, texture
//! size, blocking poll) were each refuted by measurement. D3D12 states the cause
//! itself; this module asks it.
//!
//! Two things happen here:
//!  - DRED is forced ON before the device exists (it cannot be enabled later), so
//!    the driver records the last GPU operation and any page fault;
//!  - at the first failed submission, GetDeviceRemovedReason() and the DRED
//!    breadcrumbs are printed: a GPU timeout (DEVICE_HUNG), an invalid command, a
//!    page fault, and which queue/resource was involved.

#![allow(non_snake_case)]

use std::sync::Once;
use windows::core::Interface;
use windows::Win32::Graphics::Direct3D12 as d3d12;

static ONCE: Once = Once::new();
static REPORTED: Once = Once::new();

/// Force DRED on. Must run before any ID3D12Device is created.
pub fn enable_dred() {
    ONCE.call_once(|| unsafe {
        let mut settings: Option<d3d12::ID3D12DeviceRemovedExtendedDataSettings> = None;
        match d3d12::D3D12GetDebugInterface(&mut settings) {
            Ok(()) => match settings {
                Some(s) => {
                    s.SetAutoBreadcrumbsEnablement(d3d12::D3D12_DRED_ENABLEMENT_FORCED_ON);
                    s.SetPageFaultEnablement(d3d12::D3D12_DRED_ENABLEMENT_FORCED_ON);
                    eprintln!("dred: forced ON (breadcrumbs + page faults)");
                }
                None => eprintln!("dred: settings came back null"),
            },
            Err(e) => eprintln!("dred: D3D12GetDebugInterface failed: {e:?}"),
        }
    });
}

fn describe(reason: windows::core::HRESULT) -> &'static str {
    if reason == windows::Win32::Graphics::Dxgi::DXGI_ERROR_DEVICE_HUNG {
        "DEVICE_HUNG (a GPU operation exceeded its time budget)"
    } else if reason == windows::Win32::Graphics::Dxgi::DXGI_ERROR_DEVICE_REMOVED {
        "DEVICE_REMOVED (driver reset or device gone)"
    } else if reason == windows::Win32::Graphics::Dxgi::DXGI_ERROR_DEVICE_RESET {
        "DEVICE_RESET"
    } else if reason == windows::Win32::Graphics::Dxgi::DXGI_ERROR_DRIVER_INTERNAL_ERROR {
        "DRIVER_INTERNAL_ERROR"
    } else if reason == windows::Win32::Graphics::Dxgi::DXGI_ERROR_INVALID_CALL {
        "INVALID_CALL (malformed command)"
    } else {
        "unknown reason"
    }
}

/// Called after a submission: prints the removal reason and DRED breadcrumbs once.
pub fn report_if_lost(child: &d3d12::ID3D12GraphicsCommandList, what: &str) {
    unsafe {
        let dev: d3d12::ID3D12Device = match child.cast::<d3d12::ID3D12DeviceChild>() {
            Ok(c) => match c.GetDevice() {
                Ok(d) => d,
                Err(_) => return,
            },
            Err(_) => return,
        };
        let reason = match dev.GetDeviceRemovedReason() {
            Ok(()) => return,
            Err(e) => e.code(),
        };
        let mut first = false;
        REPORTED.call_once(|| first = true);
        eprintln!("dred: device lost at {what}: {reason:?} -- {}", describe(reason));
        if !first {
            return;
        }
        if let Ok(dred) = dev.cast::<d3d12::ID3D12DeviceRemovedExtendedData>() {
            match dred.GetAutoBreadcrumbsOutput() {
                Ok(out) => {
                    let mut node = out.pHeadAutoBreadcrumbNode as *mut d3d12::D3D12_AUTO_BREADCRUMB_NODE;
                    let mut i = 0;
                    while !node.is_null() && i < 12 {
                        let n = &*node;
                        let last = n.pLastCompletedBreadcrumbOp;
                        let ops = n.pCommandHistory;
                        let done = if last.is_null() { 0 } else { (*last).0 };
                        let total = n.BreadcrumbCount;
                        eprintln!("dred:   queue {:?}: {}/{} operations completed", n.pCommandQueue, done, total);
                        if !ops.is_null() && total > 0 {
                            let start = (done as usize).saturating_sub(3);
                            let end = std::cmp::min(total as usize, done as usize + 2);
                            for k in start..end {
                                let op = (*ops.add(k)).0;
                                eprintln!("dred:     op[{k}] = {op} ({})", op_name(op));
                            }
                        }
                        node = n.pNext;
                        i += 1;
                    }
                }
                Err(e) => eprintln!("dred: no breadcrumbs: {e:?}"),
            }
            match dred.GetPageFaultAllocationOutput() {
                Ok(pf) => {
                    eprintln!("dred: page fault at {:?}", pf.PageFaultVA);
                    if !pf.pHeadExistingAllocation.is_null() {
                        let a = &*pf.pHeadExistingAllocation;
                        eprintln!("dred:   faulting allocation {:?} type {:?}", a.pObjectName, a.AllocationType);
                    }
                }
                Err(_) => eprintln!("dred: no page fault reported"),
            }
        } else {
            eprintln!("dred: device does not expose ID3D12DeviceRemovedExtendedData");
        }
    }
}

fn op_name(op: i32) -> &'static str {
    match op {
        0 => "SetPipelineState",
        3 => "DrawInstanced",
        4 => "DrawIndexedInstanced",
        5 => "ExecuteIndirect",
        7 => "CopyTextureRegion",
        8 => "CopyBufferRegion",
        10 => "ClearRenderTargetView",
        12 => "ResourceBarrier",
        14 => "ExecuteCommandLists",
        24 => "Dispatch",
        _ => "(other)",
    }
}