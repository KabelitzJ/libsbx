using System.Runtime.InteropServices;

namespace Sbx.Core.Math
{

  /// <summary>Four floats, matching a shader's float4.</summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct Vector4
  {
    /// <summary>X component.</summary>
    public float X;
    /// <summary>Y component.</summary>
    public float Y;
    /// <summary>Z component.</summary>
    public float Z;
    /// <summary>W component.</summary>
    public float W;

    /// <summary>Creates a vector.</summary>
    /// <param name="x">X component.</param>
    /// <param name="y">Y component.</param>
    /// <param name="z">Z component.</param>
    /// <param name="w">W component.</param>
    public Vector4(float x, float y, float z, float w)
    {
      X = x;
      Y = y;
      Z = z;
      W = w;
    }

    /// <inheritdoc/>
    public override string ToString() => $"({X}, {Y}, {Z}, {W})";

  } // struct Vector4

} // namespace Sbx.Core.Math
