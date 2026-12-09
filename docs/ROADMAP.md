<!--
Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
SPDX-License-Identifier: Apache-2.0
-->

# Roadmap

This is direction, not a delivery commitment.

## Release policy

Version 0.2.0 is the first General Availability release. The 0.2.x series
delivers backward-compatible features and fixes incrementally, typically one
primary feature per release. Source and binary compatibility within the series
are important release checks. Version 0.3.0 is the milestone for completing and
stabilizing the features below.

## 0.2.1 — retry and rate-limit handling (planned)

- [x] Opt-in retry policy with bounded backoff, jitter, and `Retry-After`
- [x] Preserve the 0.2.0 client options layout
- [x] Updated provider models and multimodal fixtures
- [x] Sanitizer and static-analysis jobs, plus CI reliability improvements

## 0.2.2 — streaming (planned)

- [ ] Streaming provider responses and cooperative cancellation

## 0.2.3 — structured output (planned)

- [ ] Structured-output helpers and validation

## 0.2.4 — tracing (planned)

- [ ] Trace schema versioning and replay

## 0.2.5 — package managers (planned)

- [ ] Package-manager manifests and installation coverage

## 0.3.0 — milestone (planned)

- [ ] Stabilize and integrate the incremental 0.2.x features
- [ ] Review compatibility, documentation, examples, and end-to-end coverage

## 0.2.0 — simplified core

Released on July 24, 2026.

- [x] One provider-independent `AIClient` orchestration loop
- [x] OpenAI, Anthropic, Gemini, and OpenAI-compatible clients
- [x] Normalized text, image, audio, file, and extension content
- [x] Session-owned message history and typed process-local state
- [x] Class and callback tools with parallel execution
- [x] Console, file, memory, callback, and POSIX syslog tracers
- [x] Mockable libcurl transport boundary
- [x] Secretless provider fixture tests
- [x] Convenience model configurations and real-provider usage examples
- [x] CMake install package and Doxygen target

## Later

- Optional first-party OpenTelemetry adapter
- Model routing and fallback
- MCP client tools
- Embeddings, retrieval, reranking, and RAG utilities

New subsystems should prove a small runtime interface before adding convenience
layers. Templates remain ordinary type-safety helpers rather than a
metaprogramming architecture.
