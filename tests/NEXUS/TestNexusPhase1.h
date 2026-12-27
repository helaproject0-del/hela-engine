#pragma once

namespace Hela::NEXUS {

// Runs the comprehensive HELA NEXUS Phase 1 test suite:
// - Quaternion normalization and numerical stability
// - 3D covariance construction and transformations
// - Perspective Jacobian projection and 2D conic computation
// - AxisAlignedBoundingBox containment and extent calculations
// - Binary little-endian PLY importer validation
// - Robust rejection of ASCII, truncated, oversized, or malformed PLY files
// - Empty scene safety and state guard invariants
// Returns 0 on complete pass, or number of failed assertions
int RunNexusPhase1Tests();

// Measures real empirical performance on procedural and binary PLY datasets
void RunNexusPhase1Benchmark();

// Runs real-world 3DGS PLY validation with genuine third-party datasets and GPU hardware timer measurements
void RunNexusRealWorldValidation();

// Runs comprehensive isolated CPU sorting benchmarks comparing std::sort vs single-threaded & parallel Radix Sort
void RunNexusRadixBenchmark();

// Runs comprehensive SH storage and ingestion benchmarks (Phase 2B.2)
void RunNexusSHStorageBenchmark();

// Runs comprehensive View-Dependent SH evaluation benchmarks and rendering validation (Phase 2B.3)
void RunNexusSHEvaluationBenchmark();

// Runs the Phase 2B.4.1 Benchmark Integrity, Timing Accuracy & Performance Stability Audit
void RunNexusTelemetryAudit();

// Runs the Phase 2C.1 Multi-threaded Culling & Projection Empirical Benchmark
void RunNexusParallelCullingBenchmark();

// Runs the Phase 2C.2 Hierarchical Spatial Culling & Adaptive Gaussian LOD Benchmark
void RunNexusSpatialHierarchyBenchmark();

// Runs the Phase 2C.2.1 Deep Performance, Hierarchy, LOD & RX 580 GPU Telemetry Audit
void RunNexusPhase2C2Audit();

// Runs the Phase 2C.2.2 Final Verification Pass (Rendering Correctness, Multi-Distance LOD, Tail/DPM)
void RunNexusPhase2C22Verification();

} // namespace Hela::NEXUS
