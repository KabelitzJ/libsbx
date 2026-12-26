using System;
using Sbx.Core;
using Sbx.Core.Math;

namespace Sbx.Core.Components
{

  /// <summary>
  /// One mesh drawn many times in a single instanced draw, e.g. trees, houses or props. There is no node per object, nothing re-uploaded per frame, and every instance frustum-culled on the GPU.
  /// Backed by the engine's instanced_mesh_renderer.
  /// The mesh (SetGeometry) and the instances (SetInstances) are swapped in at the end of the frame, like MeshRenderer's geometry.
  /// Opaque and alpha-masked materials only.
  /// </summary>
  public class InstancedMeshRenderer : Component
  {

    /// <summary>The mesh every instance draws; same rules as MeshRenderer.SetGeometry (no tint: use the material, or each instance's Color).</summary>
    /// <param name="positions">Vertex positions, relative to the node.</param>
    /// <param name="normals">One normal per vertex.</param>
    /// <param name="uvs">One texture coordinate per vertex.</param>
    /// <param name="indices">Triangle list, counter-clockwise when seen from the side the normal points to.</param>
    /// <param name="colors">Per-vertex colors, or empty for white.</param>
    /// <exception cref="System.ArgumentException">The vertex arrays differ in length.</exception>
    public void SetGeometry(ReadOnlySpan<Vector3> positions, ReadOnlySpan<Vector3> normals, ReadOnlySpan<Vector2> uvs, ReadOnlySpan<uint> indices, ReadOnlySpan<Color> colors = default)
    {
      if (positions.Length != normals.Length || positions.Length != uvs.Length)
      {
        throw new ArgumentException("positions, normals and uvs must all have the same length");
      }

      if (!colors.IsEmpty && colors.Length != positions.Length)
      {
        throw new ArgumentException("colors, when provided, must have the same length as positions");
      }

      unsafe
      {
        fixed (Vector3* positionsPtr = positions)
        fixed (Vector3* normalsPtr = normals)
        fixed (Vector2* uvsPtr = uvs)
        fixed (Color* colorsPtr = colors)
        fixed (uint* indicesPtr = indices)
        {
          InternalCalls.InstancedMeshRenderer_SetGeometry(UUID, positionsPtr, normalsPtr, uvsPtr, colorsPtr, (uint)positions.Length, indicesPtr, (uint)indices.Length);
        }
      }
    }

    /// <summary>Instances a mesh asset (an imported model or Mesh.Primitive), replacing any SetGeometry mesh; null draws nothing.</summary>
    /// <param name="mesh">The mesh, or null.</param>
    public void SetMesh(Mesh? mesh)
    {
      unsafe { InternalCalls.InstancedMeshRenderer_SetMesh(UUID, mesh?.UUID ?? 0ul); }
    }

    /// <summary>Overrides the material of every submesh; null clears the override, so each submesh draws with the mesh's own material.</summary>
    /// <param name="material">The material, or null.</param>
    public void SetMaterial(Material? material)
    {
      unsafe { InternalCalls.InstancedMeshRenderer_SetMaterial(UUID, material?.UUID ?? 0ul); }
    }

    /// <summary>
    /// Draws distant instances with other impostor atlases than the mesh's own, so renderers sharing a mesh can look different far away too.
    /// The atlases need the same layout as the mesh's; size, center, outline and switch distance still come from the mesh's import settings, and a mesh without an impostor ignores this.
    /// The outline is fitted to the mesh's own color atlas and cuts off anything outside it, so give the mesh the fullest look, such as the one with leaves.
    /// The mesh's own atlases stay visible until the new ones have loaded.
    /// </summary>
    /// <param name="color">The color atlas, or null for the mesh's own. Must be an asset, not a texture created at runtime.</param>
    /// <param name="normal">The normal atlas, or null for the mesh's own. Must be an asset with the texture type Data in its import settings; load it as Rgba8Unorm, or it is kept in memory twice.</param>
    public void SetImpostor(Texture2D? color, Texture2D? normal)
    {
      unsafe { InternalCalls.InstancedMeshRenderer_SetImpostor(UUID, color?.UUID ?? 0ul, normal?.UUID ?? 0ul); }
    }

    /// <summary>Replaces every instance (empty: draws nothing).</summary>
    /// <param name="instances">The new instances.</param>
    public void SetInstances(ReadOnlySpan<InstanceData> instances)
    {
      unsafe
      {
        fixed (InstanceData* ptr = instances)
        {
          InternalCalls.InstancedMeshRenderer_SetInstances(UUID, ptr, (uint)instances.Length);
        }
      }
    }

    /// <summary>Above 1 keeps every instance's detail longer, below 1 switches them to coarser levels sooner; multiplies the mesh's and the project's LOD bias.</summary>
    public float LodBias
    {
      get { unsafe { return InternalCalls.InstancedMeshRenderer_GetLodBias(UUID); } }
      set { unsafe { InternalCalls.InstancedMeshRenderer_SetLodBias(UUID, value); } }
    }

  } // class InstancedMeshRenderer

} // namespace Sbx.Core.Components
