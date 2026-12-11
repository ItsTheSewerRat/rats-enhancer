# From a CVar name to a reversible control

## How WuWa found the live variable

The WuWa resolver starts with two reflected methods on the engine's `KismetSystemLibrary`: `GetConsoleVariableFloatValue` and `GetConsoleVariableIntValue`. It checks their package, parameters and return types, then requires both paths to identify the same console manager and name lookup. The editor looks up a saved name when needed. A text dump of the executable supplies candidates; only a successful lookup on this build establishes registration. [Resolver](../../../../enhancers/wuwa/graphics/console_bindings.hpp)

WuWa checks the returned variable's native interface and flags before selecting a reader and writer. The control's presentation is a separate choice: an integer slider in the menu does not establish that the registered variable is an integer. A string such as a comma-separated list must survive text entry, persistence and dispatch as one value. Changing a UI widget cannot make a missing or read-only native variable writable. [Interface validation](../../../../enhancers/wuwa/graphics/console_interfaces.hpp)

## How an edit reaches the game

The editor updates the requested state under the callback lock. A selected tick in the verified game-thread context runs `GraphicsTick` and `ConsoleGraphicsTick`. Those functions resolve pending entries and perform the native read, write and readback. A refresh can observe without applying a new override. Settled ordinary controls skip repeat work. A port needs a callback owned by its own game with equivalent threading and lifetime guarantees. [Editor](../../../../enhancers/wuwa/menu/cvar_editor.inl) · [Tick dispatch](../../../../enhancers/wuwa/addon.cpp) · [Override logic](../../../../enhancers/wuwa/graphics/graphics_runtime.inl)

## What to verify on a new title

Pick one reversible, runtime-writable variable whose effect is easy to recognize. Use this sequence before adding bulk import or linked controls.

| Action | Expected evidence |
| --- | --- |
| Open the editor with the override off | Record its registered type, current value and priority if exposed. Opening the page produces no write. |
| Apply a distinct in-range value | Observe the request on the owning thread. Read back through the typed interface and check the visible or measured effect. |
| Disable the control | Compare the value **and priority** with the state immediately before the override. Repeat after changing the game setting before enabling. |
| Let the game or another setting replace the value while owned, then disable | The newer value survives. Repeat with the same value at a different priority if the engine exposes priority. |
| Try an unregistered name or a rejected setter | Identify the failed step, release any partial ownership, and allow unrelated controls to keep working. |

WuWa keeps three distinct values: the first observed baseline displayed by the editor, the original saved when it takes ownership, and the last value it applied. It also tracks the original and applied priorities. On disable it restores only while current value and priority still match its write. On a rejected write it attempts rollback; that attempt can also fail. An engine that exposes no priority requires an ownership rule based on the information it actually provides.

**Evidence from WuWa:** On game patch 3.8 a gameplay tester confirmed that the string CVar `wp.Runtime.OverrideGridLoadingRanges` worked. A UI capture showed distinct current and baseline values for a numeric CVar. An archived standalone fixture exercised numeric enable/disable, priority restoration and an intervening external change against simulated storage. Those observations leave live string-priority restoration unverified. For another title, repeat the sequence with its own registration, getter, setter and dispatch path.
