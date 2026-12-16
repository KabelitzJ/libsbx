namespace Sbx.Core
{

  /// <summary>An event a clip played past, as authored on the clip in the mesh's import settings.</summary>
  public readonly struct AnimationEvent
  {

    /// <summary>The event's name.</summary>
    public string Name { get; }
    /// <summary>Float value authored on the event.</summary>
    public float FloatParameter { get; }
    /// <summary>Int value authored on the event.</summary>
    public int IntParameter { get; }
    /// <summary>String value authored on the event.</summary>
    public string StringParameter { get; }

    /// <summary>The clip it's on.</summary>
    public string ClipName { get; }

    /// <summary>The animator layer that played it (0 is the base layer).</summary>
    public int Layer { get; }

    /// <summary>The clip's weight when it fired: its share of blend tree, crossfade and layer.</summary>
    public float Weight { get; }

    /// <summary>Creates an event, the engine does this for you.</summary>
    /// <param name="name">The name.</param>
    /// <param name="floatParameter">Float value.</param>
    /// <param name="intParameter">Int value.</param>
    /// <param name="stringParameter">String value.</param>
    /// <param name="clipName">The clip.</param>
    /// <param name="layer">Layer index.</param>
    /// <param name="weight">Clip weight.</param>
    public AnimationEvent(string name, float floatParameter, int intParameter, string stringParameter, string clipName, int layer, float weight)
    {
      Name = name;
      FloatParameter = floatParameter;
      IntParameter = intParameter;
      StringParameter = stringParameter;
      ClipName = clipName;
      Layer = layer;
      Weight = weight;
    }

  } // struct AnimationEvent

} // namespace Sbx.Core
