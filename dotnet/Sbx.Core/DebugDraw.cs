using Sbx.Core.Math;

namespace Sbx.Core
{

  /// <summary>
  /// Immediate-mode debug lines, drawn for one frame and occluded by opaque geometry.
  /// Call every frame the shape should stay visible.
  /// </summary>
  public static class DebugDraw
  {

    /// <summary>Draws a line.</summary>
    /// <param name="start">Start point.</param>
    /// <param name="end">End point.</param>
    /// <param name="color">The color.</param>
    public static void Line(Vector3 start, Vector3 end, Color color)
    {
      unsafe { InternalCalls.DebugDraw_Line(&start, &end, &color); }
    }

    /// <summary>Draws a wireframe sphere.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="color">The color.</param>
    public static void WireSphere(Vector3 center, float radius, Color color)
    {
      unsafe { InternalCalls.DebugDraw_WireSphere(&center, radius, &color); }
    }

    /// <summary>Draws an axis aligned wireframe box.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="halfExtents">Half size per axis.</param>
    /// <param name="color">The color.</param>
    public static void WireBox(Vector3 center, Vector3 halfExtents, Color color)
    {
      WireBox(center, Quaternion.Identity, halfExtents, color);
    }

    /// <summary>Draws a rotated wireframe box.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="rotation">Orientation.</param>
    /// <param name="halfExtents">Half size per axis.</param>
    /// <param name="color">The color.</param>
    public static void WireBox(Vector3 center, Quaternion rotation, Vector3 halfExtents, Color color)
    {
      unsafe { InternalCalls.DebugDraw_WireBox(&center, &rotation, &halfExtents, &color); }
    }

    /// <summary>A ring in the plane perpendicular to normal; Vector3.Up gives a ground-aligned circle.</summary>
    /// <param name="center">Center, world space.</param>
    /// <param name="normal">The plane's normal.</param>
    /// <param name="radius">Radius in world units.</param>
    /// <param name="color">The color.</param>
    public static void WireCircle(Vector3 center, Vector3 normal, float radius, Color color)
    {
      unsafe { InternalCalls.DebugDraw_WireCircle(&center, &normal, radius, &color); }
    }

  } // class DebugDraw

} // namespace Sbx.Core
