using System.Runtime.InteropServices;
using Sbx.Core.Math;

namespace Sbx.Core
{

  /// <summary>
  /// One instance of an InstancedMeshRenderer, exactly as the GPU reads it (80 bytes): an affine transform relative to the renderer's node as the top three rows of a 4x4 matrix (row i = (m_i0, m_i1, m_i2, translation_i)), plus Color, multiplied into the vertex colour (white = unchanged), and CustomData, which only the material's own shader reads.
  /// Build one with Create.
  /// </summary>
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  public struct InstanceData
  {
    /// <summary>First row of the affine transform.</summary>
    public Vector4 Row0;
    /// <summary>Second row.</summary>
    public Vector4 Row1;
    /// <summary>Third row.</summary>
    public Vector4 Row2;
    /// <summary>Multiplied into the vertex color, white leaves it unchanged.</summary>
    public Color Color;
    /// <summary>Read only by the material's own shader.</summary>
    public Vector4 CustomData;

    /// <summary>Builds an instance that is scaled, then rotated, then moved.</summary>
    /// <param name="position">The position.</param>
    /// <param name="rotation">Rotation.</param>
    /// <param name="scale">Scale.</param>
    /// <param name="color">Tint, white if null.</param>
    /// <param name="customData">Shader data.</param>
    /// <returns>The instance.</returns>
    public static InstanceData Create(Vector3 position, Quaternion rotation, Vector3 scale, Color? color = null, Vector4 customData = default)
    {
      float x = rotation.X, y = rotation.Y, z = rotation.Z, w = rotation.W;

      // Rotation matrix rows, each column scaled by the scale on that axis.
      return new InstanceData
      {
        Row0 = new Vector4((1 - 2 * (y * y + z * z)) * scale.X, 2 * (x * y - z * w) * scale.Y, 2 * (x * z + y * w) * scale.Z, position.X),
        Row1 = new Vector4(2 * (x * y + z * w) * scale.X, (1 - 2 * (x * x + z * z)) * scale.Y, 2 * (y * z - x * w) * scale.Z, position.Y),
        Row2 = new Vector4(2 * (x * z - y * w) * scale.X, 2 * (y * z + x * w) * scale.Y, (1 - 2 * (x * x + y * y)) * scale.Z, position.Z),
        Color = color ?? new Color(1.0f, 1.0f, 1.0f, 1.0f),
        CustomData = customData,
      };
    }

  } // struct InstanceData

} // namespace Sbx.Core
