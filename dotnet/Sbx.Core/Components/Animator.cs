using Sbx.Core;
using Sbx.Core.Math;
using Sbx.Managed.Interop;

namespace Sbx.Core.Components
{

  public class Animator : Component
  {

    public bool Playing
    {
      get { unsafe { return InternalCalls.Animator_GetPlaying(UUID); } }
      set { unsafe { InternalCalls.Animator_SetPlaying(UUID, value); } }
    }

    /** Name of the state currently playing (or being crossfaded from, mid-transition) -- empty if no graph is assigned. */
    /** Whether the base layer's root joint motion moves this node (or its CharacterController) instead of the mesh drifting off it. */
    public bool ApplyRootMotion
    {
      get { unsafe { return InternalCalls.Animator_GetApplyRootMotion(UUID); } }
      set { unsafe { InternalCalls.Animator_SetApplyRootMotion(UUID, value); } }
    }

    /** This frame's root motion as a world-space displacement, ready for CharacterController.Move; read it in OnAnimatorMove. */
    public Vector3 DeltaPosition
    {
      get
      {
        var value = new Vector3();
        unsafe { InternalCalls.Animator_GetDeltaPosition(UUID, &value); }
        return value;
      }
    }

    /** This frame's root turn, to multiply onto the node's local rotation. */
    public Quaternion DeltaRotation
    {
      get
      {
        var value = Quaternion.Identity;
        unsafe { InternalCalls.Animator_GetDeltaRotation(UUID, &value); }
        return value;
      }
    }

    /** Moves an IK chain's goal (world space); the end joint reaches for it by the chain's position weight. Goals persist until changed. */
    public void SetIKPosition(string chain, Vector3 position)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKPosition(UUID, chainUtf8.View, &position); }
    }

    /** Turns an IK chain's end joint toward a world-space rotation, by the chain's rotation weight. */
    public void SetIKRotation(string chain, Quaternion rotation)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKRotation(UUID, chainUtf8.View, &rotation); }
    }

    /** Where the chain's middle joint (knee, elbow) should point, world space. */
    public void SetIKHint(string chain, Vector3 position)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKHint(UUID, chainUtf8.View, &position); }
    }

    public void ClearIKHint(string chain)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_ClearIKHint(UUID, chainUtf8.View); }
    }

    /** How far a chain follows its goal position and rotation (0 to 1 each); 0 leaves the animation (or foot placement) alone. */
    public void SetIKWeights(string chain, float positionWeight, float rotationWeight)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetIKWeights(UUID, chainUtf8.View, positionWeight, rotationWeight); }
    }

    /** Turns a chain's automatic foot placement (planting the foot on the ground below it) on or off; off for a body that sinks, falls or is carried. */
    public void SetFootPlacement(string chain, bool enabled)
    {
      var chainUtf8 = new Utf8Arg(chain, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetFootPlacement(UUID, chainUtf8.View, enabled); }
    }

    /** A joint's world position in the last evaluated pose (like Unity's GetBoneTransform), for hitboxes, aiming or effects at a bone; false if there's no pose yet or no such joint. */
    public bool GetJointPosition(string joint, out Vector3 position)
    {
      var result = Vector3.Zero;
      var found = false;

      var jointUtf8 = new Utf8Arg(joint, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { found = InternalCalls.Animator_GetJointPosition(UUID, jointUtf8.View, &result); }

      position = result;

      return found;
    }

    /** Turns the head (and some spine) toward a world-space point, by weight (0 to 1). */
    public void SetLookAt(Vector3 position, float weight)
    {
      unsafe { InternalCalls.Animator_SetLookAt(UUID, &position, weight); }
    }

    /** The base layer's current state. */
    public string? CurrentStateName
    {
      get
      {
        var currentStateNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
        unsafe { while (!currentStateNameUtf8.Fits(InternalCalls.Animator_GetCurrentStateName(UUID, currentStateNameUtf8.Buffer))) { } }
        return currentStateNameUtf8.ToString();
      }
    }

    /** How many layers the graph has, the base layer included. */
    public int LayerCount
    {
      get { unsafe { return InternalCalls.Animator_GetLayerCount(UUID); } }
    }

    /** One layer's current state (0 is the base layer). */
    public string? GetCurrentStateName(int layer)
    {
      var layerStateNameUtf8 = new Utf8Result(stackalloc byte[Utf8Result.StackSize]);
      unsafe { while (!layerStateNameUtf8.Fits(InternalCalls.Animator_GetLayerStateName(UUID, layer, layerStateNameUtf8.Buffer))) { } }
      return layerStateNameUtf8.ToString();
    }

    /** A layer's index by name, -1 if the graph has none by that name. */
    public int GetLayerIndex(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetLayerIndex(UUID, nameUtf8.View); }
    }

    /** A layer's weight; always 1 for the base layer. */
    public float GetLayerWeight(int layer)
    {
      unsafe { return InternalCalls.Animator_GetLayerWeight(UUID, layer); }
    }

    /** Fades a layer in or out (0 to 1); the base layer always has full weight. */
    public void SetLayerWeight(int layer, float weight)
    {
      unsafe { InternalCalls.Animator_SetLayerWeight(UUID, layer, weight); }
    }

    public void SetLayerWeight(string layer, float weight)
    {
      var index = GetLayerIndex(layer);

      if (index >= 0)
      {
        SetLayerWeight(index, weight);
      }
    }

    public void SetFloat(string name, float value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetFloat(UUID, nameUtf8.View, value); }
    }

    public void SetBool(string name, bool value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetBool(UUID, nameUtf8.View, value); }
    }

    public void SetInt(string name, int value)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetInt(UUID, nameUtf8.View, value); }
    }

    /** Fires a trigger parameter -- consumed (reset) by the engine once this frame's transitions have been checked. */
    public void SetTrigger(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { InternalCalls.Animator_SetTrigger(UUID, nameUtf8.View); }
    }

    public float GetFloat(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetFloat(UUID, nameUtf8.View); }
    }

    public bool GetBool(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetBool(UUID, nameUtf8.View); }
    }

    public int GetInt(string name)
    {
      var nameUtf8 = new Utf8Arg(name, stackalloc byte[Utf8Arg.StackSize]);
      unsafe { return InternalCalls.Animator_GetInt(UUID, nameUtf8.View); }
    }

  } // class Animator

} // namespace Sbx.Core.Components
