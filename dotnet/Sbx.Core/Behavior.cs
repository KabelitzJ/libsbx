using System;
using Sbx.Core.Math;
using Sbx.Core.Physics;
using Sbx.Managed.Interop;

namespace Sbx.Core
{
  /// <summary>
  /// Base class of every game script. Derive from it and override the callbacks you need.
  /// Scripts run only while the game runs (Play mode or a built game), and the order between scripts is not defined.
  /// </summary>
  public abstract class Behavior : Component
  {

    /// <summary>Creates the instance. Do setup in <see cref="OnCreate"/> instead of a constructor: the script has no node yet here.</summary>
    protected Behavior()
    {
      UUID = 0;
    }

    internal Behavior(ulong uuid)
    {
      UUID = uuid;
    }

    internal static T? GetBehavior<T>(ulong uuid) where T : Component, new()
    {
      var typeName = typeof(T).FullName;

      unsafe
      {
        var classNameUtf8 = new Utf8Arg(typeName, stackalloc byte[Utf8Arg.StackSize]);
        var instance = InternalCalls.Scripting_GetInstance(uuid, classNameUtf8.View);

        return instance.Get() as T;
      }
    }

    /// <summary>The node this script is on, or null if it has none yet.</summary>
    protected Node? Node
    {
      get
      {
        return Node.Get(UUID);
      }
    }

    /// <summary>Same as <see cref="Sbx.Core.Node.AddComponent{T}"/> on this script's node.</summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>The component, or null if this script has no node.</returns>
    public T? AddComponent<T>() where T : Component, new()
    {
      return Node?.AddComponent<T>();
    }

    /// <summary>Whether this script's node has the engine component. Always false for script types, use <see cref="GetComponent{T}"/> for those.</summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>True if the node has the component.</returns>
    public bool HasComponent<T>() where T : Component
    {
      return Node != null && Node.HasComponent<T>();
    }

    /// <summary>Whether this script's node has the engine component. Always false for script types.</summary>
    /// <param name="type">The engine component type.</param>
    /// <returns>True if the node has the component.</returns>
    public bool HasComponent(Type type)
    {
      return Node != null && Node.HasComponent(type);
    }

    /// <summary>
    /// Gets an engine component or another script on the same node.
    /// Scripts are matched by their exact type, not by base class.
    /// </summary>
    /// <typeparam name="T">The component or script type.</typeparam>
    /// <returns>The component or script, or null if the node has none.</returns>
    public T? GetComponent<T>() where T : Component, new()
    {
      var componentType = typeof(T);

      if (typeof(Behavior).IsAssignableFrom(componentType))
      {
        return GetBehavior<T>(UUID);
      }

      return Node?.GetComponent<T>();
    }

    /// <summary>
    /// Called once when the script starts: when Play starts, when its scene or prefab is loaded, or when it is added at runtime.
    /// Scripts that start together are all constructed before the first OnCreate, so <see cref="GetComponent{T}"/> finds them.
    /// Called on inactive nodes too.
    /// </summary>
    public virtual void OnCreate()
    {
      
    }

    /// <summary>Called once per frame. Not called while the node is inactive.</summary>
    public virtual void OnUpdate()
    {
      
    }

    /// <summary>
    /// Called before every physics step, at the fixed timestep, so zero or several times per frame. Not called while the node is inactive.
    /// Use <see cref="Time.FixedDeltaTime"/> here.
    /// </summary>
    public virtual void OnFixedUpdate()
    {
      
    }

    /// <summary>Called once when the script goes away: its node is destroyed, its scene unloads, the script is removed or Play stops.</summary>
    public virtual void OnDestroy()
    {
      
    }

    /// <summary>Called when this node's collider starts touching another one.</summary>
    /// <param name="collision">The other node and the contact.</param>
    public virtual void OnCollisionEnter(Collision collision)
    {
      
    }

    /// <summary>Called when this node's collider stops touching another one.</summary>
    /// <param name="collision">The other node and the contact.</param>
    public virtual void OnCollisionExit(Collision collision)
    {
      
    }

    /// <summary>Called when an overlap involving a trigger collider begins.</summary>
    /// <param name="collision">The other node and the contact.</param>
    public virtual void OnTriggerEnter(Collision collision)
    {
      
    }

    /// <summary>Called when an overlap involving a trigger collider ends.</summary>
    /// <param name="collision">The other node and the contact.</param>
    public virtual void OnTriggerExit(Collision collision)
    {
    }

    /// <summary>Called on a CharacterController's node for each surface its Move or SimpleMove ran into.</summary>
    /// <param name="hit">What was hit, where, and how the controller was moving.</param>
    public virtual void OnControllerColliderHit(ControllerColliderHit hit)
    {

    }

    /// <summary>Called on an animated node's scripts for each animation event its clips play past, after the frame's poses are evaluated.</summary>
    /// <param name="animationEvent">The event's name, parameters and source clip.</param>
    public virtual void OnAnimationEvent(AnimationEvent animationEvent)
    {

    }

    /// <summary>
    /// Called on an animated node's scripts with ApplyRootMotion on, after the frame's poses.
    /// Overriding it takes the root motion over and the engine no longer applies it: read Animator.DeltaPosition and DeltaRotation and move the node yourself.
    /// </summary>
    public virtual void OnAnimatorMove()
    {

    }

    /// <summary>Called on an animated node's scripts before its pose is evaluated, when its Animator has IK chains or a look-at joint. Set IK goals for the frame here.</summary>
    /// <param name="layer">Currently always 0.</param>
    public virtual void OnAnimatorIK(int layer)
    {

    }

    /// <summary>Called on every running script after a scene loads, after that scene's own scripts ran OnCreate.</summary>
    /// <param name="scene">The loaded scene.</param>
    /// <param name="mode">How it was loaded.</param>
    public virtual void OnSceneLoaded(Scene scene, LoadSceneMode mode)
    {

    }

    /// <summary>Called on every running script after a scene unloads.</summary>
    /// <param name="scene">The unloaded scene.</param>
    public virtual void OnSceneUnloaded(Scene scene)
    {

    }

    /// <summary>Called on every running script when the active scene changes.</summary>
    /// <param name="previous">The scene that was active.</param>
    /// <param name="current">The scene that is active now.</param>
    public virtual void OnActiveSceneChanged(Scene previous, Scene current)
    {

    }

    /// <summary>Called on every running script when a gamepad connects or disconnects.</summary>
    /// <param name="device">The gamepad slot, 0 to Input.GamepadCount - 1.</param>
    /// <param name="connected">True if it was connected.</param>
    public virtual void OnGamepadConnectionChanged(int device, bool connected)
    {

    }

    /// <summary>Called on a UIButton's scripts when it is clicked.</summary>
    public virtual void OnClick()
    {
      
    }

    /// <summary>Called on a UI control's scripts when the user changes its value.</summary>
    public virtual void OnValueChanged()
    {

    }

    /// <summary>Called on a UIInputField's scripts when Enter submits it (Ctrl+Enter in a multi-line field).</summary>
    public virtual void OnSubmit()
    {

    }

    /// <summary>Called on a UIInputField's scripts when editing ends, after OnSubmit if it was submitted.</summary>
    public virtual void OnEndEdit()
    {

    }

    private void DispatchCollisionEnter(ulong otherUuid, float normalX, float normalY, float normalZ, float pointX, float pointY, float pointZ)
    {
      OnCollisionEnter(new Collision(Node.Get(otherUuid)!, new Vector3(normalX, normalY, normalZ), new Vector3(pointX, pointY, pointZ)));
    }

    private void DispatchCollisionExit(ulong otherUuid, float normalX, float normalY, float normalZ, float pointX, float pointY, float pointZ)
    {
      OnCollisionExit(new Collision(Node.Get(otherUuid)!, new Vector3(normalX, normalY, normalZ), new Vector3(pointX, pointY, pointZ)));
    }

    private void DispatchTriggerEnter(ulong otherUuid, float normalX, float normalY, float normalZ, float pointX, float pointY, float pointZ)
    {
      OnTriggerEnter(new Collision(Node.Get(otherUuid)!, new Vector3(normalX, normalY, normalZ), new Vector3(pointX, pointY, pointZ)));
    }

    private void DispatchTriggerExit(ulong otherUuid, float normalX, float normalY, float normalZ, float pointX, float pointY, float pointZ)
    {
      OnTriggerExit(new Collision(Node.Get(otherUuid)!, new Vector3(normalX, normalY, normalZ), new Vector3(pointX, pointY, pointZ)));
    }

    private void DispatchAnimationEvent(float floatParameter, int intParameter, uint layer, float weight)
    {
      unsafe
      {
        var nameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        while (!nameUtf8.Fits(InternalCalls.AnimationEvent_GetName(nameUtf8.Buffer))) { }
        var name = nameUtf8.ToString();
        var stringParameterUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        while (!stringParameterUtf8.Fits(InternalCalls.AnimationEvent_GetStringParameter(stringParameterUtf8.Buffer))) { }
        var stringParameter = stringParameterUtf8.ToString();
        var clipNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        while (!clipNameUtf8.Fits(InternalCalls.AnimationEvent_GetClipName(clipNameUtf8.Buffer))) { }
        var clipName = clipNameUtf8.ToString();

        OnAnimationEvent(new AnimationEvent(name, floatParameter, intParameter, stringParameter, clipName, (int)layer, weight));
      }
    }

    private void DispatchAnimatorIK()
    {
      OnAnimatorIK(0);
    }

    private void DispatchAnimatorMove()
    {
      if (!OverridesAnimatorMove(GetType()))
      {
        return;
      }

      unsafe { InternalCalls.Animator_MarkRootMotionHandled(); }

      OnAnimatorMove();
    }

    private static readonly System.Collections.Generic.Dictionary<Type, bool> s_animatorMoveOverrides = new();

    private static bool OverridesAnimatorMove(Type type)
    {
      if (!s_animatorMoveOverrides.TryGetValue(type, out var overrides))
      {
        var method = type.GetMethod(nameof(OnAnimatorMove), System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.Public);
        overrides = method != null && method.DeclaringType != typeof(Behavior);
        s_animatorMoveOverrides[type] = overrides;
      }

      return overrides;
    }

    private void DispatchSceneLoaded(uint handle, uint mode)
    {
      OnSceneLoaded(new Scene(handle), (LoadSceneMode)mode);
    }

    private void DispatchSceneUnloaded(uint handle)
    {
      OnSceneUnloaded(new Scene(handle));
    }

    private void DispatchActiveSceneChanged(uint previous, uint current)
    {
      OnActiveSceneChanged(new Scene(previous), new Scene(current));
    }

    private void DispatchGamepadConnectionChanged(int device, bool connected)
    {
      OnGamepadConnectionChanged(device, connected);
    }

    private void DispatchControllerColliderHit(ulong otherUuid, float pointX, float pointY, float pointZ, float normalX, float normalY, float normalZ, float directionX, float directionY, float directionZ, float moveLength)
    {
      OnControllerColliderHit(new ControllerColliderHit(Node.Get(otherUuid)!, new Vector3(pointX, pointY, pointZ), new Vector3(normalX, normalY, normalZ), new Vector3(directionX, directionY, directionZ), moveLength));
    }

  } // class Behavior

} // namespace Sbx.Core

