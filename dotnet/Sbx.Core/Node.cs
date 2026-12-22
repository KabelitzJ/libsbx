using Sbx.Managed.Interop;

namespace Sbx.Core
{

  /// <summary>
  /// An object in a loaded scene: a name, a layer, a place in the hierarchy and a set of components.
  /// Using a node after it was destroyed logs an error and does nothing.
  /// </summary>
  public sealed class Node : Managed.INativeHandle
  {
    private static Dictionary<ulong, Node> _nodeCache = new Dictionary<ulong, Node>();

    private Dictionary<Type, Component> _componentCache = new Dictionary<Type, Component>();

    private ulong _uuid { get; }

    /// <summary>The node's persistent id.</summary>
    public ulong UUID => _uuid;

    ulong Managed.INativeHandle.Handle => _uuid;

    internal Node(ulong uuid)
    {
      _uuid = uuid;
    }

    internal static Node? Get(ulong uuid)
    {
      if (uuid == 0)
      {
        return null;
      }

      if (!_nodeCache.TryGetValue(uuid, out var node))
      {
        node = new Node(uuid);

        _nodeCache.Add(uuid, node);
      }

      return node;
    }

    /// <summary>Used by the engine to turn a stored id back into a node, e.g. for a Node field set in the inspector.</summary>
    /// <param name="handle">The node's id.</param>
    /// <returns>The node, or null for id 0.</returns>
    public static object? FromHandle(ulong handle) => Get(handle);

    /// <summary>Keeps the node's top-level node, with all its children, alive across single-mode scene loads.</summary>
    /// <param name="node">The node.</param>
    public static void DontDestroyOnLoad(Node node)
    {
      unsafe { InternalCalls.Node_DontDestroyOnLoad(node.UUID); }
    }

    /// <summary>The node's name. Names need not be unique.</summary>
    public string? Name
    {
      get
      {
        var tagUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!tagUtf8.Fits(InternalCalls.Tag_GetTag(_uuid, tagUtf8.Buffer))) { } }
        return tagUtf8.ToString();
      }
      set
      {
        var tagUtf8 = new Utf8Arg(value, stackalloc byte[Utf8Arg.StackSize]);
        unsafe { InternalCalls.Tag_SetTag(_uuid, tagUtf8.View); }
      }
    }

    /// <summary>Index of the node's layer among the project's named layers, 0 to 31. See LayerMask.FromLayer.</summary>
    /// <exception cref="System.ArgumentOutOfRangeException">Set to a value outside 0 to 31.</exception>
    public int Layer
    {
      get
      {
        unsafe { return InternalCalls.Node_GetLayer(_uuid); }
      }
      set
      {
        if (value < 0 || value > 31)
        {
          throw new ArgumentOutOfRangeException(nameof(value), value, "Layer must be in 0-31");
        }

        unsafe { InternalCalls.Node_SetLayer(_uuid, (byte)value); }
      }
    }

    /// <summary>Gets an engine component or a script on this node. Scripts are matched by their exact type, not by base class.</summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>The component or script, or null if the node has none.</returns>
    public T? GetComponent<T>() where T : Component, new()
    {
      var componentType = typeof(T);

      if (typeof(Behavior).IsAssignableFrom(componentType))
      {
        return Behavior.GetBehavior<T>(_uuid);
      }

      if (!HasComponent<T>())
      {
        _componentCache.Remove(componentType);
        return null;
      }

      if (!_componentCache.TryGetValue(componentType, out var component))
      {
        component = new T { UUID = _uuid };
        _componentCache.Add(componentType, component);
      }

      return component as T;
    }

    /// <summary>Whether this node has the engine component. Always false for script types, use <see cref="GetComponent{T}"/> for those.</summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>True if the node has the component.</returns>
    public bool HasComponent<T>() where T : Component
    {
      unsafe
      {
        return InternalCalls.Behavior_HasComponent(_uuid, typeof(T));
      }
    }

    /// <summary>Whether this node has the engine component. Always false for script types.</summary>
    /// <param name="type">The engine component type.</param>
    /// <returns>True if the node has the component.</returns>
    public bool HasComponent(Type type)
    {
      unsafe
      {
        return InternalCalls.Behavior_HasComponent(_uuid, type);
      }
    }

    /// <summary>
    /// Adds an engine component or a script. If the node already has one of this type, returns it.
    /// A script added while the game runs gets OnCreate before this returns.
    /// </summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>The component or script.</returns>
    public T? AddComponent<T>() where T : Component, new()
    {
      var componentType = typeof(T);

      if (typeof(Behavior).IsAssignableFrom(componentType))
      {
        unsafe
        {
          var classNameUtf8 = new Utf8Arg(componentType.FullName, stackalloc byte[Utf8Arg.StackSize]);
          InternalCalls.Scripting_AttachScript(_uuid, classNameUtf8.View);
        }

        return Behavior.GetBehavior<T>(_uuid);
      }

      if (HasComponent<T>())
      {
        return GetComponent<T>();
      }

      unsafe
      {
        InternalCalls.Behavior_AddComponent(_uuid, componentType);
      }

      var component = new T { UUID = _uuid };
      _componentCache.Add(componentType, component);

      return component;
    }

    /// <summary>Removes an engine component. Scripts cannot be removed this way.</summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>True if a component was removed.</returns>
    public bool RemoveComponent<T>() where T : Component
		{
			var componentType = typeof(T);
      var removed = false;

			unsafe { removed = InternalCalls.Behavior_RemoveComponent(_uuid, componentType); }

			if (removed && _componentCache.ContainsKey(componentType))
      {
				_componentCache.Remove(componentType);
      }

			return removed;
		}

    /// <summary>
    /// Destroys this node and all its children.
    /// The destroy is deferred until the running batch of script callbacks ends (from an event callback, until the next batch), then OnDestroy runs.
    /// </summary>
    public void Destroy()
    {
      unsafe
      {
        InternalCalls.Node_Destroy(_uuid);
      }

      _nodeCache.Remove(_uuid);
    }

    /// <summary>Moves this node under another one.</summary>
    /// <param name="parent">The new parent, or null for the top level.</param>
    public void SetParent(Node? parent)
    {
      unsafe
      {
        InternalCalls.Node_SetParent(_uuid, parent?._uuid ?? 0);
      }
    }

    /// <summary>
    /// Finds the first node with this name in any loaded scene.
    /// Searches every node, so cache the result instead of calling it every frame.
    /// </summary>
    /// <param name="name">The exact name.</param>
    /// <returns>The node, or null if there is none.</returns>
    public static Node? Find(string name)
    {
      ulong uuid;

      unsafe
      {
        var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
        uuid = InternalCalls.Node_FindByName(nameUtf8.View);
      }

      return Get(uuid);
    }

    /// <summary>
    /// Finds a node below this one by name, searching its children, their children and so on, depth first.
    /// Use it to reach a part of an instantiated prefab, such as a socket or a model piece.
    /// </summary>
    /// <param name="name">The exact name.</param>
    /// <returns>The first node with that name below this one, or null if there is none.</returns>
    public Node? FindChild(string name)
    {
      ulong uuid;

      unsafe
      {
        var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
        uuid = InternalCalls.Node_FindChild(_uuid, nameUtf8.View);
      }

      return Get(uuid);
    }

    /// <summary>Creates an empty node in the active scene.</summary>
    /// <param name="name">The node's name.</param>
    /// <returns>The new node.</returns>
    public static Node? Create(string name)
    {
      ulong uuid;

      unsafe
      {
        var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
        uuid = InternalCalls.Node_Create(nameUtf8.View);
      }

      return Get(uuid);
    }

    /// <summary>Creates a copy of a prefab in the active scene. Its scripts get OnCreate before this returns, if the game is running.</summary>
    /// <param name="path">Path of the prefab asset.</param>
    /// <param name="parent">The parent for the new node, or null for the top level.</param>
    /// <returns>The prefab's root node, or null if the prefab could not be loaded.</returns>
    public static Node? Instantiate(string path, Node? parent = null)
    {
      ulong uuid;

      unsafe
      {
        var pathUtf8 = new Utf8Arg(path, stackalloc byte[Utf8Arg.StackSize]);
        uuid = InternalCalls.Node_InstantiatePrefab(pathUtf8.View, parent?._uuid ?? 0);
      }

      return Get(uuid);
    }

    /// <summary>
    /// Activates or deactivates this node. Scripts on an inactive node get no OnUpdate or OnFixedUpdate.
    /// Only this node changes, its children keep their own state.
    /// </summary>
    /// <param name="active">False to deactivate.</param>
    public void SetActive(bool active)
    {
      unsafe { InternalCalls.Node_SetActive(_uuid, active); }
    }

    /// <summary>
    /// Activates or deactivates this node and every node below it, which hides or shows a whole model.
    /// A child that was inactive on its own becomes active again when the subtree is activated.
    /// </summary>
    /// <param name="active">False to deactivate.</param>
    public void SetSubtreeActive(bool active)
    {
      unsafe { InternalCalls.Node_SetSubtreeActive(_uuid, active); }
    }

    /// <summary>Whether this node itself is active. Does not look at its parents.</summary>
    public bool IsActive
    {
      get { unsafe { return InternalCalls.Node_GetIsActive(_uuid); } }
    }

  } // class Node

} // namespace Sbx.Core
