<!--
Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
SPDX-License-Identifier: Apache-2.0
-->

# Changelog

NeuralPlus uses `MAJOR.MINOR.PATCH` version numbers. During the 0.2 series,
patch releases can add backward-compatible features and fixes, usually with
one primary feature per release. Version 0.3.0 marks the next feature
milestone. Breaking API changes require an appropriately versioned release and
migration guidance.

## Unreleased

## 0.2.1 - Unreleased

### Added

- Opt-in retry and rate-limit handling with bounded exponential backoff,
  jitter, and `Retry-After` support for the built-in provider clients.
- Updated provider model configurations and multimodal fixtures.
- Sanitizer and static-analysis CI jobs.

### Changed

- Preserve the 0.2.0 `ClientOptions` layout; enable retries by wrapping an
  HTTP transport instead of adding a field to the options structure.
- Use macOS 15 for the hosted CI build and improve CI dependency resilience.
- Clarify contributor copyright notices while retaining the Apache 2.0 license.

## 0.2.0 - 2026-07-24

First General Availability release.

### Highlights

- Ready-to-use model configurations for current OpenAI, Anthropic, and Gemini
  models, while retaining arbitrary model IDs.
- Real-provider chatbot, custom-model, and multimodal examples with secretless
  CI smoke tests.
- Bounded provider rounds, tool-call totals, parallel callbacks, response
  bodies, and response headers.
- Immutable validated tool-declaration snapshots, provider-specific tool
  options, and composition with native server tools.
- Protocol continuation without local tool calls and conservative cumulative
  token-usage accounting.
- Expanded normalized multimodal provider input and output handling, fixtures,
  and documentation.
- Documentation and portability hardening.

### Changed

- Replaced the bootstrap `Agent`/`Model`/registry design with one `AIClient`
  orchestration base and small provider clients.
- Made `Session` the owner of normalized messages and generic tool state.
- Replaced observer and decorator layers with a direct multi-tracer collection.
- Moved from the MIT License to the Apache License 2.0.
- Added mandatory libcurl and nlohmann/json dependencies.

### Added

- OpenAI Responses, Anthropic Messages, Gemini generateContent, and
  OpenAI-compatible Chat Completions clients.
- Normalized multimodal messages, tool calls, usage, and provider errors.
- `FunctionTool` and `FunctionAIClient` convenience adapters.
- Console, JSON Lines file, in-memory, callback, and POSIX syslog tracers.
- Production libcurl transport and deterministic mock transport.
- Mock-only provider tests, Doxygen target, install package, and expanded
  platform CI.

### Removed

- `Agent`, `Model`, `ModelDecorator`, `ToolRegistry`, `TypedTool`,
  `StateStore`, and `RunObserver`.
