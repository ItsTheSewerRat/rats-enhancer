// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cmath>
namespace wuwa::visibility {
// Preserve the native opacity, including partially transparent HUD elements.
struct LayoutAlpha { float original=1, applied=1; bool captured=false; };

template<class ReadAlpha,class WriteAlpha>
bool ApplyLayoutAlpha(LayoutAlpha* state,bool visible,ReadAlpha read,WriteAlpha write,float opacity=1) {
  if(visible && opacity==1 && !state->captured)return true;
  float current=0;
  if(!read(&current) || !std::isfinite(current) || current<0 || current>1)return false;
  if(!state->captured || current!=state->applied) {
    state->captured=false;
    if(current<=0)return visible; // Never expose a natively transparent item.
    state->original=current;
  }
  const float value=visible?state->original*opacity:0;
  if(current!=value && (!write(value) || !read(&current) || current!=value))return false;
  state->applied=value;
  state->captured=!visible || opacity!=1;
  return true;
}

enum class State { Idle, QueueHide, Hidden, QueueRestore, Restored, Refused, NativeChanged, Retired, RetryRestore, RetryHide };
enum class Identity { Live, Retired, Unreadable };
struct Control {
  State state = State::Idle;
  bool owned = false, original = false, before = false, after = false;
  uint64_t changed_ms = 0;
  uint32_t thread = 0;
};
inline const char* Name(State state) {
  switch (state) {
    case State::Idle: return "Visible / unchanged";
    case State::QueueHide: return "Hide queued";
    case State::Hidden: return "Hidden (visibility readback passed)";
    case State::QueueRestore: return "Restore queued";
    case State::Restored: return "Restored (visibility readback passed)";
    case State::Refused: return "Refused: unavailable, inactive or signature mismatch";
    case State::NativeChanged: return "Game changed state; ownership released";
    case State::Retired: return "Object replaced/destroyed; ownership retired";
    case State::RetryRestore: return "Restore pending; validation/readback failed";
    case State::RetryHide: return "Hide pending; validation/readback failed";
  }
  return "Unknown";
}
inline void Request(Control* c, bool hide) {
  if (hide && !c->owned) c->state = State::QueueHide;
  else if(hide && c->owned && (c->state==State::QueueRestore || c->state==State::RetryRestore))c->state=State::RetryHide;
  else if (!hide && c->owned) c->state = State::QueueRestore;
  else if (!hide && c->state == State::QueueHide) c->state = State::Idle;
}
// A native show on the same validated object starts a new hide transaction when
// the user still requests hiding. Call only after current ancestry validation.
inline void MaintainHidden(Control* c) {
  c->owned = false;
  Request(c, true);
}
// When the other input-layout variant is observed active, do not later restore
// this now-inactive variant. That would enable both keyboard and controller UI.
inline void RetireInactiveVariant(Control* c) {
  c->owned = false;
  c->state = State::NativeChanged;
}
// Host supplies identity and current active state from one validated callback.
// No pointer arithmetic or guessed engine calls live in this policy layer.
inline void Step(Control* c, Identity identity, bool readable, bool current,
                 bool (*set)(void*, bool), void* context, uint64_t now, uint32_t thread) {
  if (!c->owned && c->state != State::QueueHide) return;
  c->changed_ms = now; c->thread = thread;
  if (identity == Identity::Retired) { c->owned = false; c->state = State::Retired; return; }
  if (identity != Identity::Live || !readable) {
    if(!c->owned)c->state=State::Refused;
    else if(c->state!=State::QueueRestore && c->state!=State::RetryRestore)c->state=State::RetryHide;
    else c->state=State::RetryRestore;
    return;
  }
  // A failed hide must never be retried as a restore. If its write succeeded
  // but readback failed, accept the hidden state without exposing it again.
  if(c->state==State::RetryHide) {
    if(c->owned && !current){c->state=State::Hidden;return;}
    c->owned=false;c->state=State::QueueHide;
  }
  if (c->owned && current) { c->owned = false; c->state = State::NativeChanged; return; }
  if (c->state == State::QueueHide) {
    if (!current) { c->state = State::Refused; return; } // Never claim a natively hidden group.
    c->original = current; c->before = current; c->owned = true;
    if (set(context, false)) { c->after = false; c->state = State::Hidden; }
    else c->state = State::RetryHide;
  } else if (c->state == State::QueueRestore || c->state == State::RetryRestore) {
    if (set(context, c->original)) { c->after = c->original; c->owned = false; c->state = State::Restored; }
    else c->state = State::RetryRestore;
  }
}
} // namespace wuwa::visibility
