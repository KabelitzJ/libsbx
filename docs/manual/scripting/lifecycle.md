# Lifecycle and callbacks

A script is a class that derives from <xref:Sbx.Core.Behavior>.
You attach it to a node and override the callbacks you need.
Scripts run only while the game runs, and the order between scripts is not defined.

## The main callbacks

| Callback | When |
|---|---|
| `OnCreate` | once, when the script starts |
| `OnUpdate` | every frame |
| `OnFixedUpdate` | before every physics step, so zero or several times per frame |
| `OnDestroy` | once, when the script goes away |

`OnUpdate` and `OnFixedUpdate` are skipped while the node is inactive.
`OnCreate` and `OnDestroy` still run.

Do setup in `OnCreate`, not in a constructor.
Scripts that start together are all constructed before the first `OnCreate`, so they can find each other there.

```csharp
using Sbx.Core;

public class LifecycleLogger : Behavior
{
  private int _fixedSteps;

  public override void OnCreate()
  {
    Logger.Info("{0} created", Node?.Name);
  }

  public override void OnFixedUpdate()
  {
    ++_fixedSteps;
  }

  public override void OnDestroy()
  {
    Logger.Info("ran {0} fixed steps", _fixedSteps);
  }
}
```

## Event callbacks

| Callback | Called on |
|---|---|
| `OnCollisionEnter`, `OnCollisionExit` | nodes whose colliders touch, see [Physics](physics.md) |
| `OnTriggerEnter`, `OnTriggerExit` | nodes in a trigger overlap |
| `OnControllerColliderHit` | a CharacterController's node |
| `OnAnimationEvent`, `OnAnimatorMove`, `OnAnimatorIK` | an animated node |
| `OnClick` | a UI button |
| `OnValueChanged` | a UI control the user changed |
| `OnSubmit`, `OnEndEdit` | a UI input field |
| `OnSceneLoaded`, `OnSceneUnloaded`, `OnActiveSceneChanged` | every running script |
| `OnGamepadConnectionChanged` | every running script |
