# Time

<xref:Sbx.Core.Time> gives the frame and step durations in seconds.

| Property | Use |
|---|---|
| `DeltaTime` | movement and timers in `OnUpdate` |
| `FixedDeltaTime` | anything in `OnFixedUpdate` |
| `UnscaledDeltaTime` | menus and effects that must run while the game is slowed or paused |
| `TimeScale` | game speed: 1 normal, 0 frozen |

```csharp
using Sbx.Core;

public class HitStop : Behavior
{
  public float Duration = 0.1f;

  private float _remaining;

  public override void OnUpdate()
  {
    if (Input.IsKeyPressed(KeyCode.H))
    {
      _remaining = Duration;
      Time.TimeScale = 0.05f;
    }
    else if (_remaining > 0.0f)
    {
      _remaining -= Time.UnscaledDeltaTime;

      if (_remaining <= 0.0f)
      {
        Time.TimeScale = 1.0f;
      }
    }
  }
}
```

`TimeScale` also slows physics, navigation, particles and animation.
Audio keeps its normal speed.
