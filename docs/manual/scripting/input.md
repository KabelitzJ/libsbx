# Input

## Actions

An action is a named input such as `jump` with any number of keys, mouse buttons or gamepad inputs bound to it.
Define actions in **Project Settings > Input Map**, then query them by name with <xref:Sbx.Core.Input>.

This script expects the actions `left`, `right`, `forward`, `back` and `jump`:

```csharp
using Sbx.Core;
using Sbx.Core.Math;

public class ActionExample : Behavior
{
  public override void OnUpdate()
  {
    Vector2 move = Input.GetVector("left", "right", "forward", "back");

    if (move.X != 0.0f || move.Y != 0.0f)
    {
      Logger.Info("move {0} {1}", move.X, move.Y);
    }

    if (Input.IsActionJustPressed("jump"))
    {
      Logger.Info("jump");
    }
  }
}
```

| Query | Meaning |
|---|---|
| `IsActionPressed` | held |
| `IsActionJustPressed`, `IsActionJustReleased` | went down or up this frame |
| `GetActionStrength` | 0 to 1, past the deadzone |
| `GetAxis`, `GetVector` | opposing actions as an axis or a direction |

The "just" queries also work in `OnFixedUpdate`, where they are true on the first step after the change.

## Raw keys, buttons and mouse

For raw input the names differ: `IsKeyDown` means held and `IsKeyPressed` means went down this frame.
The same holds for mouse and gamepad buttons.
Raw presses last one frame, so use actions in `OnFixedUpdate`.

For mouse look, capture the cursor and read the movement:

```csharp
using Sbx.Core;
using Sbx.Core.Math;

public class MouseLook : Behavior
{
  public override void OnCreate()
  {
    Input.MouseMode = MouseMode.Captured;
  }

  public override void OnUpdate()
  {
    Vector2 delta = Input.MouseDelta();

    if (delta.X != 0.0f || delta.Y != 0.0f)
    {
      Logger.Info("looked {0} {1}", delta.X, delta.Y);
    }
  }
}
```

In the editor, Escape releases a captured cursor.

## Gamepads

Bind gamepad inputs to actions, and the same script works for keyboard and gamepad.
For direct access use `Input.GetConnectedGamepads` and `Input.GetGamepadAxis`.

## Rebinding

<xref:Sbx.Core.InputMap> changes bindings while the game runs.
`SaveOverrides` stores them for the player and `LoadOverrides` applies them on the next run.

```csharp
using Sbx.Core;

public class RebindJump : Behavior
{
  private bool _waiting;

  public override void OnCreate()
  {
    InputMap.LoadOverrides();
  }

  public override void OnUpdate()
  {
    if (Input.IsKeyPressed(KeyCode.F1))
    {
      _waiting = true;
      return;
    }

    if (_waiting && Input.TryGetPressedEvent(out var pressed) && pressed != null)
    {
      InputMap.ActionEraseEvents("jump");
      InputMap.ActionAddEvent("jump", pressed);
      InputMap.SaveOverrides();
      _waiting = false;

      Logger.Info("jump is now {0}", pressed.ToDisplayString());
    }
  }
}
```
