# PointSnap v1.0 (Unreal Engine 5.8 — VR)

**PointSnap** is a modular point-to-point snapping and assembly system built for **Unreal Engine 5.8 VR** (OpenXR, Meta Quest, and PCVR). It turns individual physics-enabled actors into cohesive multi-part assemblies with smooth magnetic snapping, Ghost Previews, two-handed tension disassembly, and live assembly validation.

> **Full Online Documentation:** [https://nekrasovle.github.io/docs/](https://nekrasovle.github.io/docs/)

---

## Quick Start (4 Steps)

1. **Create or Pick a Socket Profile (`USnapSocketProfile`)**  
   Create a Data Asset (**Miscellaneous → Data Asset → PointSnap Socket Profile**) or use the included `/PointSnap/DA_DefaultSocketProfile`. Profiles define snap radii, angle tolerance, roll behavior, ghost preview style, and default audio/haptics.
2. **Add Components to Your Actor**  
   - Add a `USnapControllerComponent` to the actor (manages grab state, snapping interpolation, ghost previews, physics, and assembly tracking).
   - Add one or more `USnapSocketComponent` instances at your connection points. Align each socket's **`+X` arrow** pointing **outward**, directly toward the mating socket.
   - Assign a `SocketProfile` and, for directional profiles, set the role (`Plug` or `Receiver`).
3. **Configure Compatibility in the 2D Interaction Matrix**  
   - Identical profiles (`ProfileA == ProfileB`) are compatible automatically.
   - To connect different profiles, open **Project Settings → Plugins → PointSnap** (or your `USnapInteractionMatrix` asset) and enable the corresponding cell in the 2D grid.
4. **Mark Stationary Bases (Optional)**  
   Actors with `Mobility != Movable` (`Static` or `Stationary`—such as workbenches, mounts, or walls) are automatically treated as immovable assembly bases. For a movable actor that should always act as an assembly root, set `bIsAssemblyBase = true` on its `USnapControllerComponent`.

---

## Core Architecture

### `USnapSocketProfile`
A shared Data Asset defining the behavior of a socket type (edits propagate immediately in the editor):
- **Identification:** `bIsDirectional` — switches between directional (`Plug` ↔ `Receiver`) and `Bidirectional` snapping.
- **Geometry & Magnetics:** `SnapRadius` (default `10 cm`), `SearchRadius` (default `20 cm`), `AngleToleranceDegrees` (default `45°`), and `RollMode`:
  - `Fixed` — locked roll alignment (rails, wings, optics).
  - `Stepped` — discrete roll increments of `360° / RollSnapSteps` (e.g. `4` for 90° structural beams).
  - `Free360` — unrestricted roll around the connection axis (pipes, hoses, rods).
- **Ghost Preview:** `GhostMode` (`Cylinder`, `MeshGhost`, or `None`), cylinder dimensions, `GhostScale`, and ghost materials. Choose `None` if you drive custom visuals via `OnSnapCandidateChanged` / `OnSnapProximityChanged`.
- **Default Feedback:** `DefaultSnapSound`, `DefaultDetachSound`, `DefaultSnapHaptic`, and `DefaultDetachHaptic`.

### `UPointSnapSettings` & `USnapInteractionMatrix`
Configured under **Project Settings → Plugins → PointSnap**:
- **Global Defaults:** Project-wide defaults for `DefaultSnapDuration`, `DefaultDetachTensionDistance`, `bDefaultGrabAttachedPartPicksUpAssembly`, `bDefaultEnableTensionDisassembly`, `bDefaultPreserveInitialPhysicsState`, and `DefaultSocketProfile`.
- **Ghost Preview Controls:** `bDefaultShowGhostPreview`, `bShowAllAvailableGhosts`, `MaxVisibleGhosts`, and `GhostPreviewMaxDistance`.
- **2D Interaction Matrix (`USnapInteractionMatrix`):** A `[Profile A × Profile B]` grid to allow or block cross-profile connections and override `DetachTensionDistance`, audio, and haptics per pair.

### `USnapSocketComponent`
Represents a single connection port on an actor:
- **Socket:** `SocketProfile` and `SocketRole` (hidden for bidirectional profiles).
- **Editor Visualization:** 3D `+X` direction arrow (`bDrawArrow`, `ArrowSize`, `ArrowColor`), radius spheres, alignment cone, and `bShowGhost` (when `GhostMode == Cylinder`).
- **Socket Events:** `OnSnapSocketConnected(USnapSocketComponent* ConnectedSocket)` and `OnSnapSocketDisconnected()`.

### `USnapControllerComponent`
The per-actor controller coordinating snapping, physics, and assembly state:
- **Smart Tick:** Automatically activates ticking only while the actor is grabbed, interpolating into a snap, or experiencing detach tension—idle parts incur zero per-frame tick cost.
- **Dynamic Scale Preservation:** Preserves an actor's original world scale cleanly when attaching to scaled parents and detaching back into the world.
- **Per-Actor Overrides:** `bIsAssemblyBase` and `bOverride_*` toggles for `SnapDuration`, `bShowGhostPreview`, `bGrabAttachedPartPicksUpAssembly`, `bEnableTensionDisassembly`, and `bPreserveInitialPhysicsState`.
- **Assembly Tracking:** Enable `bEnableAssemblyTracking` on a root or sub-assembly actor and configure `ValidationMode` (`AllSocketsOccupied` or `RequiredSocketsOccupied`) along with `RequiredSocketNames` to receive completion and breakage events.

### `UPointSnapWorldSubsystem`
A per-world `UWorldSubsystem` that maintains the active `USnapSocketComponent` registry. Because socket registration is scoped to each `UWorld` with automatic cleanup on deinitialization, PointSnap is safe across **PIE sessions**, **multi-world setups**, and **Seamless Travel**.

---

## Grab Integration

PointSnap supports three grab integration methods, evaluated in priority order:

1. **`ISnapGrabbableInterface` *(Recommended)***  
   Implement `ISnapGrabbableInterface` in C++ or Blueprint on the grabbable actor or any of its `UActorComponent`s:
   - `IsSnapGrabbed()` — returns `true` while held by a VR hand/controller.
   - `GetSnapGrabbingHand()` — returns the holding hand identifier (e.g., `"Left"` or `"Right"`).
   - `GetSnapGrabAttachComponent()` — optional `USceneComponent` (such as a `MotionControllerComponent`) to re-attach the actor to when detaching from a socket.
   - If you add a grab component dynamically after `BeginPlay`, call `RefreshGrabComponents()` on the actor's `USnapControllerComponent`.
2. **Unreal VR Template Fallback (`BP_GrabComponent`)**  
   Works out of the box with the standard VR Template `BP_GrabComponent` by automatically reading `bIsHeld`, `GetHeldByHand`, and `motionControllerRef`.
3. **Manual Notifications**  
   Drive grab state directly from your own VR interaction system by calling `NotifyGrabbed()` and `NotifyDropped()` on `USnapControllerComponent` from Blueprint or C++.

---

## Blueprint & C++ Events (`USnapControllerComponent`)

| Event | Parameters | Description |
|---|---|---|
| `OnSnapCandidateChanged` | `bHasCandidate`, `CandidateTransform`, `HeldSocket`, `TargetSocket` | Fires when a valid target socket enters or leaves candidate range. |
| `OnSnapProximityChanged` | `ProximityAlpha` (`0..1`), `bCanSnap`, `HeldSocket`, `TargetSocket` | Reports normalized proximity within `SnapRadius` (`0.0` at edge, `1.0` at center). |
| `OnSnapCompleted` | `HeldSocket`, `TargetSocket` | Fires when the held actor finishes snapping into `TargetSocket`. |
| `OnSnapDetached` | *(none)* | Fires when the actor detaches from its connected socket. |
| `OnSnapTensionChanged` | `TensionAlpha` (`0..1`) | Reports normalized pull progress during two-handed or base-pull disassembly. |
| `OnSubAssemblyCompleted` | `SubAssemblyActor`, `ConnectedParts` | Fires when a local sub-assembly satisfies its socket validation rules. |
| `OnFullAssemblyCompleted` | `RootAssemblyActor`, `AllConnectedParts` | Fires on the tracked root (`bEnableAssemblyTracking = true`) when the entire assembly is complete. |
| `OnAssemblyBroken` | `RootActor`, `DetachedPart` | Fires when a part is detached from a completed assembly. |

---

## Troubleshooting & FAQ

**Why aren't two sockets snapping together?**  
Verify that both actors have a `USnapControllerComponent`, the held actor is reporting grab state (`IsSnapGrabbed()` / `NotifyGrabbed()`), the sockets are within `SnapRadius` and `AngleToleranceDegrees`, and neither socket is already occupied.

**My part snaps backwards or sideways. How should sockets be oriented?**  
Each `USnapSocketComponent`'s local **`+X` axis** (the editor arrow) must point **outward** from the surface, facing the incoming socket. During a snap, the two sockets' `+X` axes align anti-parallel (head-to-head).

**Two sockets with the same profile still won't snap—why?**  
If `bIsDirectional` is enabled on the `USnapSocketProfile`, one socket must be set to `Plug` and the other to `Receiver`. Two `Plug`s or two `Receiver`s will not snap together.

**Why won't sockets with different `USnapSocketProfile` assets snap?**  
Cross-profile snapping is disabled by default. Open **Project Settings → Plugins → PointSnap**, locate the **2D Interaction Matrix**, and enable the cell intersecting the two profiles.

**My workbench or wall moves when I attach or pull a part from it.**  
Set the base actor's root component `Mobility` to `Static` or `Stationary` (`Mobility != Movable`), or enable `bIsAssemblyBase = true` on its `USnapControllerComponent`.

**I spawn or attach my grab component at runtime and PointSnap doesn't detect grabs.**  
`USnapControllerComponent` caches grab components during `BeginPlay`. After dynamically adding a component that implements `ISnapGrabbableInterface` (or `BP_GrabComponent`), call `RefreshGrabComponents()` on the controller.

---

## Documentation & Support

For full API references, setup walkthroughs, and advanced guides, visit:  
**[https://nekrasovle.github.io/docs/](https://nekrasovle.github.io/docs/)**
