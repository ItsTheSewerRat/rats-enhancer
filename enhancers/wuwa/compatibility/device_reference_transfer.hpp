// SPDX-License-Identifier: MIT
#pragma once
namespace wuwa::device_ownership {
// The upgrade transfers one reference. Move all other wrapper-owned references
// to the proxy without changing the underlying object's total reference count.
template<class Native, class Proxy>
void Transfer(Native* native, Proxy* proxy, unsigned references) {
  for (unsigned i = 1; i < references; ++i) {
    proxy->AddRef();
    native->Release();
  }
}
}
