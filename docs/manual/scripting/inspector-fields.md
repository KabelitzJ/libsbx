# Inspector fields

Public fields of a script appear in the Inspector.
The values are saved with the scene, and each node has its own.

Supported types are `float`, `int`, `bool`, `string`, `Vector2`, `Vector3`, `Color`, any enum, `LayerMask`, `Node`, `Material`, `Texture2D`, `AudioClip` and `Mesh`.

The value you write in the code is the default.
Assign `Node` fields by dragging a node from the Hierarchy, and asset fields from the Asset Browser.

## Attributes

The attributes are in `Sbx.Core.Attributes`.

| Attribute | Effect |
|---|---|
| `[Inspector("Label")]` | sets the label, or shows the field read-only with `IsReadOnly = true` |
| `[Tooltip("...")]` | help text on hover |
| `[Header("...")]` | a separator with a title above the field |
| `[Range(min, max)]` | a slider for `float` and `int` |
| `[ClampValue(min, max)]` | a drag box limited to the range |
| `[HideInInspector]` | hides a public field |

```csharp
using Sbx.Core;
using Sbx.Core.Attributes;
using Sbx.Core.Math;

public class Turret : Behavior
{
  public enum FireMode { Single, Burst }

  [Header("Targeting")]
  [Tooltip("The node to aim at.")]
  public Node? Target;

  [Range(1.0, 100.0)]
  public float Reach = 20.0f;

  [Header("Firing")]
  public FireMode Mode = FireMode.Single;

  [Inspector("Muzzle Offset")]
  public Vector3 MuzzleOffset = new Vector3(0.0f, 1.0f, 0.0f);

  [HideInInspector]
  public int ShotsFired;
}
```
