using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  /// <summary>Plays the animation graph of a skinned mesh and drives its parameters, layers and IK. The animator on an unskinned model's prefab plays the model's clips on its child nodes instead, such as turning wheels, and has parameters and layers but no root motion, IK or look-at.</summary>
  public class Animator : Component
  {

    /// <summary>Whether the animator is advancing.</summary>
    public bool Playing
    {
      get { unsafe { return InternalCalls.Animator_GetPlaying(UUID); } }
      set { unsafe { InternalCalls.Animator_SetPlaying(UUID, value); } }
    }

    /// <summary>Whether the base layer's root joint motion moves this node (or its CharacterController) instead of the mesh drifting off it.</summary>
    public bool ApplyRootMotion
    {
      get { unsafe { return InternalCalls.Animator_GetApplyRootMotion(UUID); } }
      set { unsafe { InternalCalls.Animator_SetApplyRootMotion(UUID, value); } }
    }

    /// <summary>This frame's root motion as a world-space displacement, ready for CharacterController.Move; read it in OnAnimatorMove.</summary>
    public Vector3 DeltaPosition
    {
      get
      {
        var value = new Vector3();
        unsafe { InternalCalls.Animator_GetDeltaPosition(UUID, &value); }
        return value;
      }
    }

    /// <summary>This frame's root turn, to multiply onto the node's local rotation.</summary>
    public Quaternion DeltaRotation
    {
      get
      {
        var value = Quaternion.Identity;
        unsafe { InternalCalls.Animator_GetDeltaRotation(UUID, &value); }
        return value;
      }
    }

    /// <summary>
    /// Moves an IK chain's goal (world space); the end joint reaches for it by the chain's position weight.
    /// Goals persist until changed.
    /// </summary>
    /// <param name="chain">Name of the IK chain.</param>
    /// <param name="position">The goal for the end joint.</param>
    public void SetIKPosition(string chain, Vector3 position)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKPosition(UUID, chainUtf8.View, &position); }
    }

    /// <summary>Turns an IK chain's end joint toward a world-space rotation, by the chain's rotation weight.</summary>
    /// <param name="chain">Name of the IK chain.</param>
    /// <param name="rotation">The world space rotation to turn toward.</param>
    public void SetIKRotation(string chain, Quaternion rotation)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKRotation(UUID, chainUtf8.View, &rotation); }
    }

    /// <summary>Where the chain's middle joint (knee, elbow) should point, world space.</summary>
    /// <param name="chain">Name of the IK chain.</param>
    /// <param name="position">Where the middle joint should point.</param>
    public void SetIKHint(string chain, Vector3 position)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKHint(UUID, chainUtf8.View, &position); }
    }

    /// <summary>Removes a chain's middle joint hint.</summary>
    /// <param name="chain">Name of the IK chain.</param>
    public void ClearIKHint(string chain)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_ClearIKHint(UUID, chainUtf8.View); }
    }

    /// <summary>How far a chain follows its goal position and rotation (0 to 1 each); 0 leaves the animation (or foot placement) alone.</summary>
    /// <param name="chain">Name of the IK chain.</param>
    /// <param name="positionWeight">How far to follow the goal position, 0 to 1.</param>
    /// <param name="rotationWeight">How far to follow the goal rotation, 0 to 1.</param>
    public void SetIKWeights(string chain, float positionWeight, float rotationWeight)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKWeights(UUID, chainUtf8.View, positionWeight, rotationWeight); }
    }

    /// <summary>Turns a chain's automatic foot placement (planting the foot on the ground below it) on or off; off for a body that sinks, falls or is carried.</summary>
    /// <param name="chain">Name of the IK chain.</param>
    /// <param name="enabled">False to stop planting the foot.</param>
    public void SetFootPlacement(string chain, bool enabled)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetFootPlacement(UUID, chainUtf8.View, enabled); }
    }

    /// <summary>A joint's world position in the last evaluated pose, for hitboxes, aiming or effects at a bone.</summary>
    /// <param name="joint">The joint's name in the model.</param>
    /// <param name="position">The position.</param>
    /// <returns>False if there is no pose yet or no such joint.</returns>
    public bool GetJointPosition(string joint, out Vector3 position)
    {
      var result = Vector3.Zero;
      var found = false;

      var jointUtf8 = new Utf8Arg(joint, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { found = InternalCalls.Animator_GetJointPosition(UUID, jointUtf8.View, &result); }

      position = result;

      return found;
    }

    /// <summary>Turns the head (and some spine) toward a world-space point, by weight (0 to 1).</summary>
    /// <param name="position">The point to look at.</param>
    /// <param name="weight">0 to 1.</param>
    public void SetLookAt(Vector3 position, float weight)
    {
      unsafe { InternalCalls.Animator_SetLookAt(UUID, &position, weight); }
    }

    /// <summary>
    /// The base layer's current state, empty if no graph is assigned.
    /// During a crossfade this is still the state being left.
    /// </summary>
    public string? CurrentStateName
    {
      get
      {
        var currentStateNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!currentStateNameUtf8.Fits(InternalCalls.Animator_GetCurrentStateName(UUID, currentStateNameUtf8.Buffer))) { } }
        return currentStateNameUtf8.ToString();
      }
    }

    /// <summary>How many layers the graph has, the base layer included.</summary>
    public int LayerCount
    {
      get { unsafe { return InternalCalls.Animator_GetLayerCount(UUID); } }
    }

    /// <summary>One layer's current state.</summary>
    /// <param name="layer">Layer index, 0 is the base layer.</param>
    /// <returns>The state name, or null if there is none.</returns>
    public string? GetCurrentStateName(int layer)
    {
      var layerStateNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!layerStateNameUtf8.Fits(InternalCalls.Animator_GetLayerStateName(UUID, layer, layerStateNameUtf8.Buffer))) { } }
      return layerStateNameUtf8.ToString();
    }

    /// <summary>A layer's index by name, -1 if the graph has none by that name.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The index, or -1 if the graph has no layer by that name.</returns>
    public int GetLayerIndex(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetLayerIndex(UUID, nameUtf8.View); }
    }

    /// <summary>A layer's weight; always 1 for the base layer.</summary>
    /// <param name="layer">Layer index, 0 is the base layer.</param>
    /// <returns>The weight, always 1 for the base layer.</returns>
    public float GetLayerWeight(int layer)
    {
      unsafe { return InternalCalls.Animator_GetLayerWeight(UUID, layer); }
    }

    /// <summary>
    /// Where a layer is in the cycle of its current state, 0 to 1.
    /// </summary>
    /// <param name="layer">The layer.</param>
    /// <returns>The fraction of the cycle, or 0 if there is no such layer.</returns>
    public float GetNormalizedTime(int layer)
    {
      unsafe { return InternalCalls.Animator_GetNormalizedTime(UUID, layer); }
    }

    /// <summary>
    /// Moves a layer to a point in the cycle of its current state, for example to sync it to another animator.
    /// </summary>
    /// <param name="layer">The layer.</param>
    /// <param name="time">The fraction of the cycle, 0 to 1.</param>
    public void SetNormalizedTime(int layer, float time)
    {
      unsafe { InternalCalls.Animator_SetNormalizedTime(UUID, layer, time); }
    }

    /// <summary>
    /// The fraction of a cycle, 0 to 1, that every layer's first state starts in, so a squad of identical soldiers does not idle in step.
    /// Setting it also moves every layer to that point now, so set it before the animator plays.
    /// </summary>
    public float CycleOffset
    {
      get { unsafe { return InternalCalls.Animator_GetCycleOffset(UUID); } }
      set { unsafe { InternalCalls.Animator_SetCycleOffset(UUID, value); } }
    }

    /// <summary>
    /// Fades a layer in or out.
    /// The base layer always has full weight.
    /// </summary>
    /// <param name="layer">The layer.</param>
    /// <param name="weight">0 to 1.</param>
    public void SetLayerWeight(int layer, float weight)
    {
      unsafe { InternalCalls.Animator_SetLayerWeight(UUID, layer, weight); }
    }

    /// <summary>
    /// Fades a layer in or out.
    /// The base layer always has full weight.
    /// </summary>
    /// <param name="layer">The layer.</param>
    /// <param name="weight">0 to 1.</param>
    public void SetLayerWeight(string layer, float weight)
    {
      var index = GetLayerIndex(layer);

      if (index >= 0)
      {
        SetLayerWeight(index, weight);
      }
    }

    /// <summary>Sets a float parameter of the graph.</summary>
    /// <param name="name">The name.</param>
    /// <param name="value">The new value.</param>
    public void SetFloat(string name, float value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetFloat(UUID, nameUtf8.View, value); }
    }

    /// <summary>Sets a bool parameter of the graph.</summary>
    /// <param name="name">The name.</param>
    /// <param name="value">The new value.</param>
    public void SetBool(string name, bool value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetBool(UUID, nameUtf8.View, value); }
    }

    /// <summary>Sets an int parameter of the graph.</summary>
    /// <param name="name">The name.</param>
    /// <param name="value">The new value.</param>
    public void SetInt(string name, int value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetInt(UUID, nameUtf8.View, value); }
    }

    /// <summary>
    /// Fires a trigger parameter.
    /// It is reset once this frame's transitions have been checked, whether or not one used it.
    /// </summary>
    /// <param name="name">The parameter.</param>
    public void SetTrigger(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetTrigger(UUID, nameUtf8.View); }
    }

    /// <summary>Reads a float parameter.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The value.</returns>
    public float GetFloat(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetFloat(UUID, nameUtf8.View); }
    }

    /// <summary>Reads a bool parameter.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The value.</returns>
    public bool GetBool(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetBool(UUID, nameUtf8.View); }
    }

    /// <summary>Reads an int parameter.</summary>
    /// <param name="name">The name.</param>
    /// <returns>The value.</returns>
    public int GetInt(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetInt(UUID, nameUtf8.View); }
    }

  } // class Animator

} // namespace Sbx.Core.Components
