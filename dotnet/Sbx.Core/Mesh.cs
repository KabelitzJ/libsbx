using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>The engine's built-in meshes, in primitive_mesh_kind's order.</summary>
  public enum PrimitiveMesh : uint
  {
    /// <summary>A cube.</summary>
    Cube = 0,
    /// <summary>A sphere.</summary>
    Sphere = 1,
    /// <summary>A plane.</summary>
    Plane = 2,
    /// <summary>A capsule.</summary>
    Capsule = 3,
    /// <summary>A cylinder.</summary>
    Cylinder = 4,
  }

  /// <summary>
  /// A mesh asset (an imported model or a built-in primitive).
  /// A shared, cached asset like AudioClip; nothing to dispose.
  /// Usable as a script field: assign it in the Inspector like a Material.
  /// </summary>
  public sealed class Mesh : Managed.INativeHandle
  {
    private readonly ulong _uuid;

    /// <summary>The asset's id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Mesh(ulong uuid)
    {
      _uuid = uuid;
    }

    /// <summary>Used by the engine to restore a reference from a stored id.</summary>
    /// <param name="handle">The id.</param>
    /// <returns>The mesh, or null for 0.</returns>
    public static object? FromHandle(ulong handle) => handle != 0 ? new Mesh(handle) : null;

    /// <summary>Loads a mesh asset.</summary>
    /// <param name="path">e.g. "models/tree.glb".</param>
    /// <returns>The mesh, or null if it cannot be loaded.</returns>
    public static Mesh? Load(string path)
    {
      ulong uuid;
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { uuid = InternalCalls.Mesh_Load(pathUtf8.View); }
      return uuid != 0 ? new Mesh(uuid) : null;
    }

    /// <summary>A built-in mesh.</summary>
    /// <param name="kind">Which one.</param>
    /// <returns>The mesh.</returns>
    public static Mesh Primitive(PrimitiveMesh kind)
    {
      ulong uuid;
      unsafe { uuid = InternalCalls.Mesh_Primitive((uint)kind); }
      return new Mesh(uuid);
    }

    /// <summary>
    /// False for a while after Load: the mesh streams in on a background thread.
    /// Instancing it before then simply draws once it's ready.
    /// </summary>
    public bool IsLoaded
    {
      get { unsafe { return InternalCalls.Mesh_IsLoaded(_uuid); } }
    }

  } // class Mesh

} // namespace Sbx.Core
