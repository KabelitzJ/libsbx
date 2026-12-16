using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>How a scene load treats the scenes already loaded.</summary>
  public enum LoadSceneMode : uint
  {
    /// <summary>Unloads every loaded scene first, except nodes marked DontDestroyOnLoad.</summary>
    Single = 0,
    /// <summary>Loads alongside the scenes already loaded.</summary>
    Additive = 1,
  }

  /// <summary>
  /// Loads, unloads and saves scenes from script.
  /// Loads take effect at the start of the next frame, so the calling script finishes its callback first.
  /// A built game can only load scenes in the project's scene list (Project Settings, Scenes).
  /// </summary>
  public static class SceneManager
  {

    /// <summary>How many enabled scenes the project's scene list has. Build indices run from 0 to this minus 1.</summary>
    public static int SceneCountInBuildSettings
    {
      get { unsafe { return InternalCalls.Scene_CountInBuildSettings(); } }
    }

    /// <summary>Number of loaded scenes, not counting the DontDestroyOnLoad scene.</summary>
    public static int SceneCount
    {
      get { unsafe { return InternalCalls.Scene_GetCount(); } }
    }

    /// <summary>Loads a scene at the start of the next frame.</summary>
    /// <param name="sceneNameOrPath">Name in the scene list (file name without extension, case-insensitive) or asset path, e.g. "levels/forest".</param>
    /// <param name="mode">Whether to replace the loaded scenes or add to them.</param>
    public static void LoadScene(string sceneNameOrPath, LoadSceneMode mode = LoadSceneMode.Single)
    {
      var nameOrPathUtf8 = new Utf8Arg(sceneNameOrPath, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Scene_LoadByName(nameOrPathUtf8.View, (uint)mode, null); }
    }

    /// <summary>Loads a scene from the scene list at the start of the next frame.</summary>
    /// <param name="buildIndex">Index in the project's scene list.</param>
    /// <param name="mode">Whether to replace the loaded scenes or add to them.</param>
    public static void LoadScene(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single)
    {
      unsafe { InternalCalls.Scene_LoadByIndex(buildIndex, (uint)mode, null); }
    }

    /// <summary>Loads in the background: the file is parsed off the main thread and its assets are loaded before the scene activates. Async loads activate in the order started.</summary>
    /// <param name="sceneNameOrPath">Name in the scene list (file name without extension, case-insensitive) or asset path, e.g. "levels/forest".</param>
    /// <param name="mode">Whether to replace the loaded scenes or add to them.</param>
    /// <returns>The operation to poll.</returns>
    public static AsyncOperation LoadSceneAsync(string sceneNameOrPath, LoadSceneMode mode = LoadSceneMode.Single)
    {
      uint handle;
      uint operation;
      var nameOrPathUtf8 = new Utf8Arg(sceneNameOrPath, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { operation = InternalCalls.Scene_LoadAsyncByName(nameOrPathUtf8.View, (uint)mode, &handle); }
      return new AsyncOperation(operation, handle);
    }

    /// <summary>Loads a scene from the scene list in the background.</summary>
    /// <param name="buildIndex">Index in the project's scene list.</param>
    /// <param name="mode">Whether to replace the loaded scenes or add to them.</param>
    /// <returns>The operation to poll.</returns>
    public static AsyncOperation LoadSceneAsync(int buildIndex, LoadSceneMode mode = LoadSceneMode.Single)
    {
      uint handle;
      uint operation;
      unsafe { operation = InternalCalls.Scene_LoadAsyncByIndex(buildIndex, (uint)mode, &handle); }
      return new AsyncOperation(operation, handle);
    }

    /// <summary>Unloads a loaded scene next frame, running OnDestroy on its scripts. The last loaded scene cannot be unloaded.</summary>
    /// <param name="scene">The scene.</param>
    /// <returns>The operation to poll.</returns>
    public static AsyncOperation UnloadSceneAsync(Scene scene)
    {
      unsafe { return new AsyncOperation(InternalCalls.Scene_Unload(scene.Handle), scene.Handle); }
    }

    /// <summary>Unloads a loaded scene by name or path.</summary>
    /// <param name="sceneNameOrPath">Name in the scene list (file name without extension, case-insensitive) or asset path, e.g. "levels/forest".</param>
    /// <returns>The operation to poll.</returns>
    public static AsyncOperation UnloadSceneAsync(string sceneNameOrPath)
    {
      var scene = GetSceneByName(sceneNameOrPath);
      return UnloadSceneAsync(scene.IsValid ? scene : GetSceneByPath(sceneNameOrPath));
    }

    /// <summary>Unloads a loaded scene by its index in the scene list.</summary>
    /// <param name="buildIndex">Index in the project's scene list.</param>
    /// <returns>The operation to poll.</returns>
    public static AsyncOperation UnloadSceneAsync(int buildIndex)
    {
      return UnloadSceneAsync(GetSceneByBuildIndex(buildIndex));
    }

    /// <summary>The scene new nodes are created in.</summary>
    /// <returns>The active scene.</returns>
    public static Scene GetActiveScene()
    {
      unsafe { return new Scene(InternalCalls.Scene_GetActive()); }
    }

    /// <summary>Makes a loaded scene the one new nodes are created in.</summary>
    /// <param name="scene">The scene.</param>
    /// <returns>False if it is not loaded.</returns>
    public static bool SetActiveScene(Scene scene)
    {
      unsafe { return InternalCalls.Scene_SetActive(scene.Handle); }
    }

    /// <summary>A loaded scene by position, in load order.</summary>
    /// <param name="index">0 to SceneCount - 1.</param>
    /// <returns>The scene.</returns>
    public static Scene GetSceneAt(int index)
    {
      unsafe { return new Scene(InternalCalls.Scene_GetAt(index)); }
    }

    /// <summary>A loaded scene by name, case-insensitive.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The scene, invalid when none is loaded.</returns>
    public static Scene GetSceneByName(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return new Scene(InternalCalls.Scene_FindByName(nameUtf8.View)); }
    }

    /// <summary>A loaded scene by path relative to the assets directory. The extension may be omitted.</summary>
    /// <param name="path">The path.</param>
    /// <returns>The scene, invalid when none is loaded.</returns>
    public static Scene GetSceneByPath(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return new Scene(InternalCalls.Scene_FindByPath(pathUtf8.View)); }
    }

    /// <summary>A loaded scene by its index in the scene list.</summary>
    /// <param name="buildIndex">Index in the project's scene list.</param>
    /// <returns>The scene, invalid when it is not loaded.</returns>
    public static Scene GetSceneByBuildIndex(int buildIndex)
    {
      unsafe { return new Scene(InternalCalls.Scene_FindByBuildIndex(buildIndex)); }
    }

    /// <summary>Moves the node's top-level node, with its children, into another loaded scene.</summary>
    /// <param name="node">The node.</param>
    /// <param name="scene">The target scene.</param>
    /// <returns>True on success.</returns>
    public static bool MoveNodeToScene(Node node, Scene scene)
    {
      unsafe { return InternalCalls.Scene_MoveNode(node.UUID, scene.Handle); }
    }

    /// <summary>Same as LoadScene(path).</summary>
    /// <param name="path">Scene name or path.</param>
    public static void Load(string path)
    {
      LoadScene(path);
    }

    /// <summary>Saves the active scene's content and registers it as a scene asset.</summary>
    /// <param name="path">Path relative to the assets directory.</param>
    public static void Save(string path)
    {
      var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Scene_Save(pathUtf8.View); }
    }

    /// <summary>Replaces every loaded scene with a fresh, empty one holding a camera, next frame. There is no unsaved-changes guard.</summary>
    public static void New()
    {
      unsafe { InternalCalls.Scene_New(); }
    }

  } // class SceneManager

} // namespace Sbx.Core
