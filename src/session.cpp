// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/session.hpp"

#include <atomic>
#include <stdexcept>
#include <utility>

using namespace std;
using namespace neuralplus;

namespace {

string make_session_id() {
    static atomic<unsigned long long> next_id{1};
    return "session-" +
           std::to_string(next_id.fetch_add(1, memory_order_relaxed));
}

void require_idle(bool active) {
    if (active) {
        throw SessionInUseError("session is already in use");
    }
}

}  // namespace

bool SessionState::contains(string_view key) const {
    lock_guard<mutex> lock(mutex_);
    return values_.find(string(key)) != values_.end();
}

void SessionState::erase(string_view key) {
    lock_guard<mutex> lock(mutex_);
    values_.erase(string(key));
}

void SessionState::clear() {
    lock_guard<mutex> lock(mutex_);
    values_.clear();
}

Session::Session(SessionOptions options)
    : id_(options.id.empty() ? make_session_id() : std::move(options.id)),
      system_message_(std::move(options.system_message)),
      messages_(std::move(options.messages)) {
    if (system_message_ && system_message_->empty()) {
        throw invalid_argument("system message must not be empty");
    }

    for (const Message& message : messages_) {
        if (message.role() == Role::system) {
            throw invalid_argument(
                "restored messages must not contain a system message; "
                "use SessionOptions::system_message");
        }
    }
}

Session::~Session() = default;

const string& Session::id() const noexcept {
    return id_;
}

void Session::set_system(string message) {
    if (message.empty()) {
        throw invalid_argument("system message must not be empty");
    }

    lock_guard<mutex> lock(messages_mutex_);
    require_idle(active_.load(memory_order_acquire));
    if (!messages_.empty()) {
        throw logic_error(
            "system message cannot change after conversation history begins");
    }
    system_message_ = std::move(message);
}

optional<string> Session::system() const {
    lock_guard<mutex> lock(messages_mutex_);
    return system_message_;
}

void Session::append(Message message) {
    if (message.role() == Role::system) {
        throw invalid_argument(
            "append does not accept system messages; use set_system");
    }

    lock_guard<mutex> lock(messages_mutex_);
    require_idle(active_.load(memory_order_acquire));
    messages_.push_back(std::move(message));
}

Session::Messages Session::messages() const {
    lock_guard<mutex> lock(messages_mutex_);
    return messages_;
}

void Session::clear_messages() {
    lock_guard<mutex> lock(messages_mutex_);
    require_idle(active_.load(memory_order_acquire));
    messages_.clear();
}

SessionState& Session::state() noexcept {
    return state_;
}

const SessionState& Session::state() const noexcept {
    return state_;
}

Session::RunLease::RunLease(Session& session) noexcept
    : session_(&session) {}

Session::RunLease::RunLease(RunLease&& other) noexcept
    : session_(other.session_) {
    other.session_ = nullptr;
}

Session::RunLease::~RunLease() {
    if (session_ != nullptr) {
        session_->release();
    }
}

Session::RunLease Session::acquire() {
    // Pairing the semantic lease with the history mutex closes the small race
    // between a public append/set_system operation and the start of generation.
    // The mutex is released immediately; it is never held during provider I/O.
    lock_guard<mutex> lock(messages_mutex_);
    bool expected = false;
    if (!active_.compare_exchange_strong(expected,
                                         true,
                                         memory_order_acquire,
                                         memory_order_relaxed)) {
        throw SessionInUseError("session is already in use");
    }
    return RunLease(*this);
}

void Session::release() noexcept {
    active_.store(false, memory_order_release);
}

void Session::append_from_client(Message message) {
    if (message.role() == Role::system) {
        throw invalid_argument(
            "client transcript must not contain system messages");
    }
    lock_guard<mutex> lock(messages_mutex_);
    messages_.push_back(std::move(message));
}
