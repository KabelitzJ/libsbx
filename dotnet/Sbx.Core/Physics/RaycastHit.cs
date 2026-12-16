using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /// <summary>What a ray or shape cast hit.</summary>
  public readonly struct RaycastHit
  {

    /// <summary>The node that was hit.</summary>
    public Node Node { get; }
    /// <summary>World space hit point.</summary>
    public Vector3 Point { get; }
    /// <summary>Surface normal at the hit.</summary>
    public Vector3 Normal { get; }
    /// <summary>Distance travelled to the hit.</summary>
    public float Distance { get; }

    /// <summary>Creates a hit description, the engine does this for you.</summary>
    /// <param name="node">The node.</param>
    /// <param name="point">World space point.</param>
    /// <param name="normal">Surface normal.</param>
    /// <param name="distance">Distance travelled to the hit.</param>
    public RaycastHit(Node node, Vector3 point, Vector3 normal, float distance)
    {
      Node = node;
      Point = point;
      Normal = normal;
      Distance = distance;
    }

  } // struct RaycastHit

} // namespace Sbx.Core.Physics
