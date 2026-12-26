using System;
using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /// <summary>Draws a mesh, including one built at runtime from vertex data.</summary>
  public class MeshRenderer : Component
  {

    /// <summary>
    /// Builds a mesh from vertex data and assigns it to this node, adding the mesh renderer if needed.
    /// Safe to call every frame for geometry that keeps changing.
    /// </summary>
    /// <param name="positions">Vertex positions, relative to the node.</param>
    /// <param name="normals">One normal per vertex.</param>
    /// <param name="uvs">One texture coordinate per vertex.</param>
    /// <param name="indices">Triangle list, counter-clockwise when seen from the side the normal points to.</param>
    /// <param name="tint">Color of the material created on the first call, later calls re-tint it.</param>
    /// <param name="colors">Per-vertex colors, or empty for white.</param>
    /// <param name="uv1s">A second texture coordinate per vertex, or empty for zeros. Shaders read it as uv1.</param>
    /// <exception cref="System.ArgumentException">The vertex arrays differ in length.</exception>
    public void SetGeometry(ReadOnlySpan<Vector3> positions, ReadOnlySpan<Vector3> normals, ReadOnlySpan<Vector2> uvs, ReadOnlySpan<uint> indices, Color? tint = null, ReadOnlySpan<Color> colors = default, ReadOnlySpan<Vector2> uv1s = default)
    {
      if (positions.Length != normals.Length || positions.Length != uvs.Length)
      {
        throw new ArgumentException("positions, normals and uvs must all have the same length");
      }

      if (!colors.IsEmpty && colors.Length != positions.Length)
      {
        throw new ArgumentException("colors, when provided, must have the same length as positions");
      }

      if (!uv1s.IsEmpty && uv1s.Length != positions.Length)
      {
        throw new ArgumentException("uv1s, when provided, must have the same length as positions");
      }

      unsafe
      {
        fixed (Vector3* positionsPtr = positions)
        fixed (Vector3* normalsPtr = normals)
        fixed (Vector2* uvsPtr = uvs)
        fixed (Vector2* uv1sPtr = uv1s)
        fixed (Color* colorsPtr = colors)
        fixed (uint* indicesPtr = indices)
        {
          if (tint.HasValue)
          {
            var tintValue = tint.Value;
            InternalCalls.MeshRenderer_SetGeometry(UUID, positionsPtr, normalsPtr, uvsPtr, uv1sPtr, colorsPtr, (uint)positions.Length, indicesPtr, (uint)indices.Length, &tintValue);
          }
          else
          {
            InternalCalls.MeshRenderer_SetGeometry(UUID, positionsPtr, normalsPtr, uvsPtr, uv1sPtr, colorsPtr, (uint)positions.Length, indicesPtr, (uint)indices.Length, null);
          }
        }
      }
    }

    /// <summary>Assigns a material to a submesh slot, adding the mesh renderer if needed.</summary>
    /// <param name="material">The material, or null to clear the slot.</param>
    /// <param name="submeshIndex">The slot.</param>
    public void SetMaterial(Material? material, int submeshIndex = 0)
    {
      unsafe { InternalCalls.MeshRenderer_SetMaterial(UUID, (uint)submeshIndex, material?.UUID ?? 0); }
    }

    /// <summary>
    /// Draws a material over every submesh, on top of their own materials, for highlights and hit flashes; pass null to remove it.
    /// Use a blended material: it draws in the transparent pass, at full detail.
    /// </summary>
    /// <param name="material">The overlay, or null to remove it.</param>
    public void SetMaterialOverlay(Material? material)
    {
      unsafe { InternalCalls.MeshRenderer_SetMaterialOverlay(UUID, material?.UUID ?? 0); }
    }

    /// <summary>Above 1 keeps this object's detail longer, below 1 switches it to coarser levels sooner; multiplies the mesh's and the project's LOD bias.</summary>
    public float LodBias
    {
      get { unsafe { return InternalCalls.MeshRenderer_GetLodBias(UUID); } }
      set { unsafe { InternalCalls.MeshRenderer_SetLodBias(UUID, value); } }
    }

  } // class MeshRenderer

} // namespace Sbx.Core.Components
