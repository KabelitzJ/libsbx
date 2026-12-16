using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>A loaded scene. Name, Path and BuildIndex are captured when the value is created, so they stay readable after the scene unloads. IsLoaded is always live.</summary>
  public readonly struct Scene : IEquatable<Scene>
  {
    internal const uint InvalidHandle = 0xFFFFFFFFu;

    /// <summary>Identifies the loaded scene.</summary>
    public uint Handle { get; }
    /// <summary>The scene's name.</summary>
    public string Name { get; }
    /// <summary>The scene's path.</summary>
    public string Path { get; }
    /// <summary>Position in the project's scene list, -1 when the scene is not in it.</summary>
    public int BuildIndex { get; }

    internal Scene(uint handle)
    {
      Handle = handle;

      if (handle == InvalidHandle)
      {
        Name = string.Empty;
        Path = string.Empty;
        BuildIndex = -1;
        return;
      }

      string? name;
      string? path;

      unsafe
      {
        var nameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        while (!nameUtf8.Fits(InternalCalls.Scene_GetName(handle, nameUtf8.Buffer))) { }
        name = nameUtf8.ToString();
        var pathUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        while (!pathUtf8.Fits(InternalCalls.Scene_GetPath(handle, pathUtf8.Buffer))) { }
        path = pathUtf8.ToString();
        BuildIndex = InternalCalls.Scene_GetBuildIndex(handle);
      }

      Name = name ?? string.Empty;
      Path = path ?? string.Empty;
    }

    /// <summary>False for a scene that was never found, e.g. GetSceneByName on a scene that is not loaded.</summary>
    public bool IsValid => Handle != InvalidHandle;

    /// <summary>Whether the scene is loaded right now.</summary>
    public bool IsLoaded
    {
      get { unsafe { return IsValid && InternalCalls.Scene_IsLoaded(Handle); } }
    }

    /// <summary>Lists the scene's top-level nodes.</summary>
    /// <returns>The nodes, empty for an invalid scene.</returns>
    public Node[] GetRootNodes()
    {
      if (!IsValid)
      {
        return Array.Empty<Node>();
      }

      Span<ulong> uuids = stackalloc ulong[64];

      var total = QueryRootNodes(uuids);

      if (total > uuids.Length)
      {
        uuids = new ulong[total];
        total = System.Math.Min(QueryRootNodes(uuids), uuids.Length);
      }

      var nodes = new Node[total];

      for (var i = 0; i < total; ++i)
      {
        nodes[i] = Node.Get(uuids[i])!;
      }

      return nodes;
    }

    private int QueryRootNodes(Span<ulong> uuids)
    {
      unsafe
      {
        fixed (ulong* uuidsPtr = uuids)
        {
          return (int)InternalCalls.Scene_GetRootNodes(Handle, uuidsPtr, (uint)uuids.Length);
        }
      }
    }

    /// <inheritdoc/>
    public bool Equals(Scene other) => Handle == other.Handle;

    /// <inheritdoc/>
    public override bool Equals(object? obj) => obj is Scene other && Equals(other);

    /// <inheritdoc/>
    public override int GetHashCode() => Handle.GetHashCode();

    /// <summary>Whether both refer to the same scene.</summary>
    /// <param name="lhs">Left scene.</param>
    /// <param name="rhs">Right scene.</param>
    /// <returns>True if they do.</returns>
    public static bool operator ==(Scene lhs, Scene rhs) => lhs.Equals(rhs);

    /// <summary>Whether they refer to different scenes.</summary>
    /// <param name="lhs">Left scene.</param>
    /// <param name="rhs">Right scene.</param>
    /// <returns>True if they do.</returns>
    public static bool operator !=(Scene lhs, Scene rhs) => !lhs.Equals(rhs);

    /// <inheritdoc/>
    public override string ToString() => IsValid ? Name : "(invalid scene)";

  } // struct Scene

  /// <summary>A queued scene load or unload. Poll it, e.g. once per OnUpdate, to drive a loading screen.</summary>
  public sealed class AsyncOperation
  {
    private readonly uint _id;
    private readonly uint _sceneHandle;

    internal AsyncOperation(uint id, uint sceneHandle)
    {
      _id = id;
      _sceneHandle = sceneHandle;
    }

    /// <summary>The scene being loaded or unloaded, looked up on each read. Its name is known once a load is done.</summary>
    public Scene Scene => new Scene(_sceneHandle);

    /// <summary>True once the operation was applied or rejected (unknown scene, unloading the last scene, ...).</summary>
    public bool IsDone
    {
      get { unsafe { return _id == 0 || InternalCalls.Scene_IsOperationDone(_id); } }
    }

    /// <summary>0 to 1. An async load reaches 0.9 when its assets are ready, then waits for AllowSceneActivation, and is 1 once done.</summary>
    public float Progress
    {
      get { unsafe { return _id == 0 ? 1.0f : InternalCalls.Scene_GetOperationProgress(_id); } }
    }

    /// <summary>False holds a loaded async scene at 0.9, e.g. until a fade finishes. Also holds back async loads started after it.</summary>
    public bool AllowSceneActivation
    {
      get { unsafe { return _id == 0 || InternalCalls.Scene_GetAllowActivation(_id); } }
      set { unsafe { InternalCalls.Scene_SetAllowActivation(_id, value ? 1u : 0u); } }
    }

  } // class AsyncOperation

} // namespace Sbx.Core
