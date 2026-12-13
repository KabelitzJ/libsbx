using System;

using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /** Which fixed texture slot to set via Material.SetTexture -- order matches interop::material_set_texture's slot argument exactly. */
  public enum MaterialTextureSlot
  {
    Albedo = 0,
    Normal = 1,
    MetallicRoughness = 2,
    Occlusion = 3,
    Emissive = 4,
  }

  /**
   * A reference to a .material asset, carried across the native boundary as a raw uuid handle via
   * INativeHandle -- same convention as Node, since Sbx.Managed can't reference either type
   * directly (see Sbx.Managed.INativeHandle's own doc comment). Used as an [Inspector] script
   * field type (drag-and-drop/asset-picker assignable, see inspector_script_section.cpp) and with
   * Components.MeshRenderer.SetMaterial to assign it to runtime-built geometry.
   *
   * IDisposable for an instance made via CreateInstance: its slot in the engine's fixed-size
   * material buffer is never freed on its own (asset_residency::release_material's own doc
   * comment), so a script that creates one per generated object -- e.g. one terrain chunk
   * material per chunk -- must Dispose it when that object goes away, or it permanently consumes
   * one of a limited number of slots. Never call Dispose on a Load()'d template material still
   * used as the source for other instances. No finalizer, same reasoning as ComputeBuffer.
   */
  public sealed class Material : Managed.INativeHandle, IDisposable
  {
    private readonly ulong _uuid;
    private bool _disposed;

    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Material(ulong uuid)
    {
      _uuid = uuid;
    }

    public static object? FromHandle(ulong handle) => handle != 0 ? new Material(handle) : null;

    public static Material? Load(string path)
    {
      ulong uuid;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.Material_Load(pathUtf8.View); }

      return uuid != 0 ? new Material(uuid) : null;
    }

    /**
     * Whether this material's real file content (not just its handle) has been applied yet.
     * Always true for a CreateInstance-made material (its fields are copied synchronously at
     * creation). For a Load()'d material, false for a while after Load() returns -- check this
     * before CreateInstance-ing a Load()'d template, or the duplicate permanently copies whatever
     * placeholder/default fields the template happened to have at that instant (duplication is a
     * one-time synchronous field copy, not a live reference to the template).
     */
    public bool IsLoaded
    {
      get { unsafe { return InternalCalls.Material_IsLoaded(_uuid); } }
    }

    /**
     * Copies source into a brand-new, independently-registered material instance -- changes made
     * to the instance (SetTexture etc.) never affect source or any other instance made from it.
     * Use this before SetTexture whenever the material is going to be shared across multiple
     * pieces of generated content (e.g. one instance per terrain chunk) rather than a single
     * one-off.
     */
    public static Material? CreateInstance(Material source)
    {
      ulong uuid;

      unsafe { uuid = InternalCalls.Material_CreateInstance(source.UUID); }

      return uuid != 0 ? new Material(uuid) : null;
    }

    /** Overwrites one of this material's fixed texture slots in place -- see CreateInstance's own doc comment about sharing. */
    public void SetTexture(MaterialTextureSlot slot, Texture texture)
    {
      unsafe { InternalCalls.Material_SetTexture(_uuid, (uint)slot, texture.UUID); }
    }

    /**
     * Overwrites one of this material's generic texture slots (0-15) in place -- what a code shader
     * without a `properties` struct reads as `material.generic_textures[index]`. Prefer
     * SetTexture(reference, ...) for shaders that declare properties. Same sharing caveat as SetTexture.
     */
    public void SetGenericTexture(int index, Texture texture)
    {
      unsafe { InternalCalls.Material_SetGenericTexture(_uuid, (uint)index, texture.UUID); }
    }

    /**
     * Overwrites one whole generic parameter float4 (0-7) in place: what a code shader without
     * a `properties` struct reads as `material.generic_params[index]`. Shaders with properties pack
     * small values together, so for them use SetFloat/SetVector/SetColor by reference; this
     * refuses (and logs) a float4 holding more than one property. Same sharing caveat as SetTexture.
     */
    public void SetGenericParam(int index, float x, float y = 0.0f, float z = 0.0f, float w = 0.0f)
    {
      unsafe { InternalCalls.Material_SetGenericParam(_uuid, (uint)index, x, y, z, w); }
    }

    /** Puts a font's SDF atlas (single channel, 0.5 = glyph edge) into a generic texture slot (0-15) -- for text a shader draws itself. Same sharing caveat as SetTexture. */
    /** A texture array in a generic slot: the shader reads it as texture_arrays[generic_textures[index]] (descriptors.slang), not textures[]. Set it once the array IsResident. */
    public void SetGenericTexture(int index, Texture2DArray array)
    {
      unsafe { InternalCalls.Material_SetGenericTextureArray(_uuid, (uint)index, array.UUID); }
    }

    public void SetGenericTexture(int index, Font font)
    {
      unsafe { InternalCalls.Material_SetGenericTextureFont(_uuid, (uint)index, font.UUID); }
    }

    /** Whether this material's shader (graph or code) has a property with this reference (e.g. "_BaseColor"). False until the shader has loaded. */
    public bool HasProperty(string reference)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_HasProperty(_uuid, referenceUtf8.View); }
    }

    /**
     * Shader property setters, by the property's reference: as shown in a graph's blackboard, or a code shader's [Property("_Reference", ...)] (else "_<field>").
     * Each writes only its own property's floats, even when several properties share one generic param.
     * Returns false for an unknown reference (or before the shader has loaded) or a value/texture mismatch. Same sharing caveat as SetTexture.
     */
    public bool SetFloat(string reference, float value) => SetValue(reference, value, 0.0f, 0.0f, 0.0f);

    public bool SetVector(string reference, Vector2 value) => SetValue(reference, value.X, value.Y, 0.0f, 0.0f);

    public bool SetVector(string reference, Vector3 value) => SetValue(reference, value.X, value.Y, value.Z, 0.0f);

    public bool SetVector(string reference, Vector4 value) => SetValue(reference, value.X, value.Y, value.Z, value.W);

    public bool SetColor(string reference, Color value) => SetValue(reference, value.R, value.G, value.B, value.A);

    public bool SetTexture(string reference, Texture texture)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetPropertyTexture(_uuid, referenceUtf8.View, texture.UUID); }
    }

    /** A texture array in a texture property's slot, for a code shader's Texture2DArray field. Set it once the array IsResident. */
    public bool SetTexture(string reference, Texture2DArray array)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetPropertyTextureArray(_uuid, referenceUtf8.View, array.UUID); }
    }

    /** A font's SDF atlas (single channel, 0.5 = glyph edge) in a texture property's slot, for text a shader draws itself. */
    public bool SetTexture(string reference, Font font)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetPropertyFont(_uuid, referenceUtf8.View, font.UUID); }
    }

    private bool SetValue(string reference, float x, float y, float z, float w)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetProperty(_uuid, referenceUtf8.View, x, y, z, w); }
    }

    /** Frees this material's slot for reuse. Only call on an instance from CreateInstance -- never on a shared Load()'d template, see the class doc comment. */
    public void Dispose()
    {
      if (_disposed)
      {
        return;
      }

      unsafe { InternalCalls.Material_Release(_uuid); }

      _disposed = true;
    }

  } // class Material

} // namespace Sbx.Core
