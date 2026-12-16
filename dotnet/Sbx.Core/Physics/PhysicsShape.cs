using System.Runtime.InteropServices;
using Sbx.Core.Math;

namespace Sbx.Core.Physics
{

  /** Mirrors scripting::physics_shape_data field for field: a query shape and its world pose. Build one through the static helpers. */
  [StructLayout(LayoutKind.Sequential)]
  internal struct PhysicsShape
  {
    /// <summary>Which shape this is.</summary>
    public uint Kind;
    /// <summary>Sphere or capsule radius.</summary>
    public float Radius;
    /// <summary>Half of the capsule's straight section.</summary>
    public float HalfHeight;
    /// <summary>Half box size per axis.</summary>
    public Vector3 HalfExtents;
    /// <summary>World space center.</summary>
    public Vector3 Position;
    /// <summary>World space rotation.</summary>
    public Quaternion Rotation;

    /// <summary>Creates a sphere.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <returns>The shape.</returns>
    public static PhysicsShape Sphere(Vector3 center, float radius) => new()
    {
      Kind = 0,
      Radius = radius,
      Position = center,
      Rotation = Quaternion.Identity,
    };

    /// <summary>Creates a box.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half of the box size per axis.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <returns>The shape.</returns>
    public static PhysicsShape Box(Vector3 center, Vector3 halfExtents, Quaternion orientation) => new()
    {
      Kind = 1,
      HalfExtents = halfExtents,
      Position = center,
      Rotation = orientation,
    };

    /// <summary>Creates a capsule whose axis is its local Y.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="height">Full height including both caps.</param>
    /// <param name="orientation">Rotation of the shape.</param>
    /// <returns>The shape.</returns>
    public static PhysicsShape Capsule(Vector3 center, float radius, float height, Quaternion orientation) => new()
    {
      Kind = 2,
      Radius = radius,
      HalfHeight = System.Math.Max(height * 0.5f - radius, 0.0f),
      Position = center,
      Rotation = orientation,
    };

  } // struct PhysicsShape

} // namespace Sbx.Core.Physics
