using System;

using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>The fixed texture slots of a material.</summary>
  public enum MaterialTextureSlot
  {
    /// <summary>Base color.</summary>
    Albedo = 0,
    /// <summary>Normal map.</summary>
    Normal = 1,
    /// <summary>Metallic and roughness.</summary>
    MetallicRoughness = 2,
    /// <summary>Ambient occlusion.</summary>
    Occlusion = 3,
    /// <summary>Emissive.</summary>
    Emissive = 4,
  }

  /// <summary>
  /// A material asset or an instance of one.
  /// Instances from CreateInstance take one of a limited number of slots until disposed.
  /// Never dispose a loaded, shared material.
  /// </summary>
  public sealed class Material : Managed.INativeHandle, IDisposable
  {
    private readonly ulong _uuid;
    private bool _disposed;

    /// <summary>The asset's id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Material(ulong uuid)
    {
      _uuid = uuid;
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The material, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new Material(handle) : null;

    /// <summary>Loads a material asset.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    /// <returns>The material, or null if it cannot be loaded.</returns>
    public static Material? Load(string path)
    {
      ulong uuid;

      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.Material_Load(pathUtf8.View); }

      return uuid != 0 ? new Material(uuid) : null;
    }

    /// <summary>
    /// Whether this material's real file content (not just its handle) has been applied yet.
    /// Always true for a CreateInstance-made material (its fields are copied synchronously at creation).
    /// For a Load()'d material, false for a while after Load() returns: check this before CreateInstance-ing a Load()'d template, or the duplicate permanently copies whatever placeholder/default fields the template happened to have at that instant (duplication is a one-time synchronous field copy, not a live reference to the template).
    /// </summary>
    public bool IsLoaded
    {
      get { unsafe { return InternalCalls.Material_IsLoaded(_uuid); } }
    }

    /// <summary>
    /// Copies source into a brand-new, independently-registered material instance: changes made to the instance (SetTexture etc.) never affect source or any other instance made from it.
    /// Use this before SetTexture whenever the material is going to be shared across multiple pieces of generated content (e.g. one instance per terrain chunk) rather than a single one-off.
    /// </summary>
    /// <param name="source">The material to copy.</param>
    /// <returns>The instance, or null on failure.</returns>
    public static Material? CreateInstance(Material source)
    {
      ulong uuid;

      unsafe { uuid = InternalCalls.Material_CreateInstance(source.UUID); }

      return uuid != 0 ? new Material(uuid) : null;
    }

    /// <summary>
    /// Overwrites one of the fixed texture slots in place.
    /// It changes every user of this material, see CreateInstance.
    /// </summary>
    /// <param name="slot">The fixed slot.</param>
    /// <param name="texture">The texture.</param>
    public void SetTexture(MaterialTextureSlot slot, Texture texture)
    {
      unsafe { InternalCalls.Material_SetTexture(_uuid, (uint)slot, texture.UUID); }
    }

    /// <summary>
    /// Overwrites a generic texture slot, which a code shader without a properties struct reads as material.generic_textures[index].
    /// Prefer SetTexture with a reference for shaders that declare properties.
    /// </summary>
    /// <param name="index">Generic texture slot, 0 to 15.</param>
    /// <param name="texture">The texture.</param>
    public void SetGenericTexture(int index, Texture texture)
    {
      unsafe { InternalCalls.Material_SetGenericTexture(_uuid, (uint)index, texture.UUID); }
    }

    /// <summary>
    /// Overwrites one generic parameter float4 for code shaders without properties.
    /// Refuses a float4 that holds more than one property.
    /// </summary>
    /// <param name="index">Generic parameter, 0 to 7.</param>
    /// <param name="x">First component.</param>
    /// <param name="y">Second component.</param>
    /// <param name="z">Third component.</param>
    /// <param name="w">Fourth component.</param>
    public void SetGenericParam(int index, float x, float y = 0.0f, float z = 0.0f, float w = 0.0f)
    {
      unsafe { InternalCalls.Material_SetGenericParam(_uuid, (uint)index, x, y, z, w); }
    }

    /// <summary>
    /// Puts a texture array into a generic texture slot, read by the shader as texture_arrays[generic_textures[index]].
    /// Set it once the array IsResident.
    /// </summary>
    /// <param name="index">Generic texture slot, 0 to 15.</param>
    /// <param name="array">The texture array.</param>
    public void SetGenericTexture(int index, Texture2DArray array)
    {
      unsafe { InternalCalls.Material_SetGenericTextureArray(_uuid, (uint)index, array.UUID); }
    }

    /// <summary>Puts a font's SDF atlas (single channel, 0.5 is the glyph edge) into a generic texture slot, for text a shader draws itself.</summary>
    /// <param name="index">Generic texture slot, 0 to 15.</param>
    /// <param name="font">The font.</param>
    public void SetGenericTexture(int index, Font font)
    {
      unsafe { InternalCalls.Material_SetGenericTextureFont(_uuid, (uint)index, font.UUID); }
    }

    /// <summary>
    /// Whether this material's shader (graph or code) has a property with this reference (e.g. "_BaseColor").
    /// False until the shader has loaded.
    /// </summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <returns>True if the shader has it and has loaded.</returns>
    public bool HasProperty(string reference)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_HasProperty(_uuid, referenceUtf8.View); }
    }

    /// <summary>Sets a float property of the shader.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="value">The new value.</param>
    /// <returns>False for an unknown reference or a mismatching type.</returns>
    public bool SetFloat(string reference, float value) => SetValue(reference, value, 0.0f, 0.0f, 0.0f);

    /// <summary>Sets a vector property of the shader.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="value">The new value.</param>
    /// <returns>False for an unknown reference or a mismatching type.</returns>
    public bool SetVector(string reference, Vector2 value) => SetValue(reference, value.X, value.Y, 0.0f, 0.0f);

    /// <summary>Sets a vector property of the shader.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="value">The new value.</param>
    /// <returns>False for an unknown reference or a mismatching type.</returns>
    public bool SetVector(string reference, Vector3 value) => SetValue(reference, value.X, value.Y, value.Z, 0.0f);

    /// <summary>Sets a vector property of the shader.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="value">The new value.</param>
    /// <returns>False for an unknown reference or a mismatching type.</returns>
    public bool SetVector(string reference, Vector4 value) => SetValue(reference, value.X, value.Y, value.Z, value.W);

    /// <summary>Sets a color property of the shader.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="value">The new value.</param>
    /// <returns>False for an unknown reference or a mismatching type.</returns>
    public bool SetColor(string reference, Color value) => SetValue(reference, value.R, value.G, value.B, value.A);

    /// <summary>
    /// Sets a texture property of the shader.
    /// It changes every user of this material.
    /// </summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="texture">The texture.</param>
    /// <returns>False for an unknown reference, a mismatching type or a shader that has not loaded.</returns>
    public bool SetTexture(string reference, Texture texture)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetPropertyTexture(_uuid, referenceUtf8.View, texture.UUID); }
    }

    /// <summary>
    /// Puts a texture array into a texture property, for a code shader's Texture2DArray field.
    /// Set it once the array IsResident.
    /// </summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="array">The texture array.</param>
    /// <returns>False for an unknown reference, a mismatching type or a shader that has not loaded.</returns>
    public bool SetTexture(string reference, Texture2DArray array)
    {
      var referenceUtf8 = new Utf8Arg(reference, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Material_SetPropertyTextureArray(_uuid, referenceUtf8.View, array.UUID); }
    }

    /// <summary>Puts a font's SDF atlas (single channel, 0.5 is the glyph edge) into a texture property, for text a shader draws itself.</summary>
    /// <param name="reference">The property's reference, e.g. "_BaseColor".</param>
    /// <param name="font">The font.</param>
    /// <returns>False for an unknown reference, a mismatching type or a shader that has not loaded.</returns>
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

    /// <summary>
    /// Frees this material's slot for reuse.
    /// Only call on an instance from CreateInstance: never on a shared Load()'d template.
    /// </summary>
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
