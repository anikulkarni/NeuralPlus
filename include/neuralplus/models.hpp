// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

/// @file
/// Ready-to-use configurations for commonly selected provider models.

#pragma once

#include "neuralplus/export.hpp"
#include "neuralplus/providers.hpp"

namespace neuralplus {
namespace models {

/// OpenAI Responses API model configurations.
namespace openai {

/// GPT-6.2 Astra configuration for demanding reasoning and engineering work.
/// @see https://developers.openai.com/api/docs/models/gpt-6.2-astra
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_6_2_astra();

/// GPT-6.2 Sol configuration for general-purpose and agentic work.
/// @see https://developers.openai.com/api/docs/models/gpt-6.2-sol
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_6_2_sol();

/// GPT-6.1 Terra configuration for visual reasoning and computer use.
/// @see https://developers.openai.com/api/docs/models/gpt-6.1-terra
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_6_1_terra();

/// GPT-6 Luna configuration for focused, high-volume tasks.
/// @see https://developers.openai.com/api/docs/models/gpt-6-luna
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_6_luna();

/// Frontier GPT-5.6 configuration for complex professional work.
///
/// @see https://developers.openai.com/api/docs/models/gpt-5.6-sol
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_5_6_sol();

/// Balanced GPT-5.6 configuration for quality- and cost-sensitive work.
///
/// @see https://developers.openai.com/api/docs/models
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_5_6_terra();

/// Efficient GPT-5.6 configuration for high-volume workloads.
///
/// @see https://developers.openai.com/api/docs/models
[[nodiscard]] NEURALPLUS_API OpenAIConfig gpt_5_6_luna();

}  // namespace openai

/// Anthropic Messages API model configurations.
namespace anthropic {

/// Claude Fable 5.2 configuration for demanding reasoning and agentic work.
/// @see https://platform.claude.com/docs/en/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_fable_5_2();

/// Claude Opus 5.5 configuration for agentic coding and knowledge work.
/// @see https://platform.claude.com/docs/en/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_opus_5_5();

/// Claude Sonnet 5.5 configuration balancing speed and intelligence.
/// @see https://platform.claude.com/docs/en/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_sonnet_5_5();

/// Claude Haiku 5.5 configuration for high-volume, latency-sensitive tasks.
/// @see https://platform.claude.com/docs/en/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_haiku_5_5();

/// Claude Fable 5 configuration.
///
/// @see https://platform.claude.com/docs/en/about-claude/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_fable_5();

/// Claude configuration for complex agentic and enterprise work.
///
/// @see https://platform.claude.com/docs/en/about-claude/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_opus_4_8();

/// Claude configuration balancing speed and frontier intelligence.
///
/// @see https://platform.claude.com/docs/en/about-claude/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_sonnet_5();

/// Fast Claude configuration for latency-sensitive workloads.
///
/// @see https://platform.claude.com/docs/en/about-claude/models/overview
[[nodiscard]] NEURALPLUS_API AnthropicConfig claude_haiku_4_5();

}  // namespace anthropic

/// Google Gemini generateContent model configurations.
namespace gemini {

/// Gemini 4 Carbon configuration for complex multimodal reasoning.
/// @see https://aistudio.google.com/docs/models/gemini-4-carbon
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_4_carbon();

/// Gemini 4 Neon configuration for fast multimodal work.
/// @see https://aistudio.google.com/docs/models/gemini-4-neon
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_4_neon();

/// Gemini 4 Hydrogen configuration for everyday multimodal work.
/// @see https://aistudio.google.com/docs/models/gemini-4-hydrogen
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_4_hydrogen();

/// Gemini 3.6 Flash configuration for agentic multimodal work.
///
/// @see https://ai.google.dev/gemini-api/docs/models/gemini-3.6-flash
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_3_6_flash();

/// Stable Gemini Flash configuration for sustained agentic workloads.
///
/// @see https://ai.google.dev/gemini-api/docs/models/gemini-3.5-flash
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_3_5_flash();

/// Cost-efficient stable Gemini Flash-Lite configuration.
///
/// @see https://ai.google.dev/gemini-api/docs/models/gemini-3.5-flash-lite
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_3_5_flash_lite();

/// Stable Gemini Pro configuration for complex reasoning and long context.
///
/// @see https://ai.google.dev/gemini-api/docs/models/gemini-2.5-pro
[[nodiscard]] NEURALPLUS_API GeminiConfig gemini_2_5_pro();

}  // namespace gemini

}  // namespace models
}  // namespace neuralplus
