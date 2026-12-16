using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>A contact passed to the collision and trigger callbacks.</summary>
  public readonly struct Collision
  {

    /// <summary>The other node.</summary>
    public Node Other { get; }
    /// <summary>Contact normal.</summary>
    public Vector3 Normal { get; }
    /// <summary>World space contact point.</summary>
    public Vector3 Point { get; }

    /// <summary>Creates a collision description, the engine does this for you.</summary>
    /// <param name="other">The other node.</param>
    /// <param name="normal">Surface normal.</param>
    /// <param name="point">World space point.</param>
    public Collision(Node other, Vector3 normal, Vector3 point)
    {
      Other = other;
      Normal = normal;
      Point = point;
    }

  } // struct Collision

} // namespace Sbx.Core.Physics
