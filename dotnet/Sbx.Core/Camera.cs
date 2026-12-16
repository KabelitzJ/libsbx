using System.Runtime.InteropServices;

using Sbx.Core.Math;
using Sbx.Core.Physics;

namespace Sbx.Core
{

  /// <summary>How a camera projects the world.</summary>
  public enum CameraProjection
  {
    /// <summary>Distant things look smaller.</summary>
    Perspective = 0,
    /// <summary>Size does not change with distance.</summary>
    Orthographic = 1,
  }

  /// <summary>What a camera shows where nothing is drawn.</summary>
  public enum CameraClearMode
  {
    /// <summary>The environment's sky or background color.</summary>
    Environment = 0,
    /// <summary>BackgroundColor, still lit by the environment.</summary>
    Color = 1,
    /// <summary>Nothing, the alpha stays 0.</summary>
    Transparent = 2,
  }

  /// <summary>When a camera draws.</summary>
  public enum CameraRenderMode
  {
    /// <summary>Every frame.</summary>
    EveryFrame = 0,
    /// <summary>Only after Render is called.</summary>
    OnDemand = 1,
  }

  /** Mirrors scripting::camera_settings_data: every camera field but the post processing and the target. */
  [StructLayout(LayoutKind.Sequential, Pack = 4)]
  internal struct CameraSettingsData
  {
    /// <summary>Perspective or orthographic.</summary>
    public uint Projection;
    /// <summary>Half the visible height in world units, for an orthographic camera.</summary>
    public float OrthographicSize;
    /// <summary>Vertical field of view in degrees.</summary>
    public float FovDegrees;
    /// <summary>Nearest visible distance.</summary>
    public float NearPlane;
    /// <summary>Farthest visible distance.</summary>
    public float FarPlane;
    /// <summary>Layers this camera draws.</summary>
    public uint CullingMask;
    /// <summary>Whether this camera shows the sun's shadows.</summary>
    public uint RenderShadows;
    /// <summary>What is shown where nothing is drawn.</summary>
    public uint ClearMode;
    /// <summary>Used with the Color clear mode.</summary>
    public Color BackgroundColor;
    /// <summary>Screen cameras draw in ascending priority, so a higher one lands on top.</summary>
    public int Priority;
    /// <summary>
    /// The normalized part of the screen drawn to: X and Y from the top left, then width and height.
    /// Ignored with a TargetTexture.
    /// </summary>
    public Vector4 Rect;
    /// <summary>When the camera draws.</summary>
    public uint RenderMode;
  } // struct CameraSettingsData

  /// <summary>A camera node's camera: GetComponent&lt;Camera&gt;(), or Camera.Main for the scene's active one.</summary>
  public class Camera : Component
  {

    /// <summary>The active scene's active camera.</summary>
    public static Camera Main
    {
      get
      {
        ulong uuid;
        unsafe { uuid = InternalCalls.Camera_GetMain(); }
        return new Camera { UUID = uuid };
      }
    }

    /// <summary>Every camera that isn't inactive: those drawing into textures first, then the screen's, each by ascending priority.</summary>
    public static Camera[] AllCameras
    {
      get
      {
        uint count;
        unsafe { count = InternalCalls.Camera_GetAll(null, 0); }

        var uuids = new ulong[count];

        unsafe
        {
          fixed (ulong* pointer = uuids)
          {
            count = System.Math.Min(count, InternalCalls.Camera_GetAll(pointer, (uint)uuids.Length));
          }
        }

        var cameras = new Camera[count];

        for (var index = 0; index < count; ++index)
        {
          cameras[index] = new Camera { UUID = uuids[index] };
        }

        return cameras;
      }
    }

    /// <summary>Draws an OnDemand camera into its TargetTexture on the next frame.</summary>
    public void Render()
    {
      unsafe { InternalCalls.Camera_Render(UUID); }
    }

    /// <summary>The texture this camera draws into at the texture's size, instead of the screen; null for the screen.</summary>
    public RenderTexture? TargetTexture
    {
      get
      {
        ulong handle;
        unsafe { handle = InternalCalls.Camera_GetTarget(UUID); }
        return RenderTexture.FromHandle(handle) as RenderTexture;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetTarget(UUID, value?.UUID ?? 0); }
      }
    }

    /// <summary>Perspective or orthographic.</summary>
    public CameraProjection Projection
    {
      get => (CameraProjection)Settings.Projection;
      set { var settings = Settings; settings.Projection = (uint)value; Settings = settings; }
    }

    /// <summary>Half the visible height in world units, for an orthographic camera.</summary>
    public float OrthographicSize
    {
      get => Settings.OrthographicSize;
      set { var settings = Settings; settings.OrthographicSize = value; Settings = settings; }
    }

    /// <summary>Vertical field of view in degrees.</summary>
    public float FovDegrees
    {
      get => Settings.FovDegrees;
      set { var settings = Settings; settings.FovDegrees = value; Settings = settings; }
    }

    /// <summary>Nearest visible distance.</summary>
    public float NearPlane
    {
      get => Settings.NearPlane;
      set { var settings = Settings; settings.NearPlane = value; Settings = settings; }
    }

    /// <summary>Farthest visible distance.</summary>
    public float FarPlane
    {
      get => Settings.FarPlane;
      set { var settings = Settings; settings.FarPlane = value; Settings = settings; }
    }

    /// <summary>Layers this camera draws.</summary>
    public LayerMask CullingMask
    {
      get => new LayerMask(Settings.CullingMask);
      set { var settings = Settings; settings.CullingMask = value.Value; Settings = settings; }
    }

    /// <summary>Whether this camera shows the sun's shadows.</summary>
    public bool RenderShadows
    {
      get => Settings.RenderShadows != 0;
      set { var settings = Settings; settings.RenderShadows = value ? 1u : 0u; Settings = settings; }
    }

    /// <summary>What is shown where nothing is drawn.</summary>
    public CameraClearMode ClearMode
    {
      get => (CameraClearMode)Settings.ClearMode;
      set { var settings = Settings; settings.ClearMode = (uint)value; Settings = settings; }
    }

    /// <summary>The node whose WorldEnvironment this camera uses instead of the scene's, or null for the scene's.</summary>
    public Node? Environment
    {
      get { unsafe { return Node.Get(InternalCalls.Camera_GetEnvironment(UUID)); } }
      set { unsafe { InternalCalls.Camera_SetEnvironment(UUID, value?.UUID ?? 0); } }
    }

    /// <summary>Used with the Color clear mode.</summary>
    public Color BackgroundColor
    {
      get => Settings.BackgroundColor;
      set { var settings = Settings; settings.BackgroundColor = value; Settings = settings; }
    }

    /// <summary>Screen cameras draw in ascending priority, so a higher one lands on top.</summary>
    public int Priority
    {
      get => Settings.Priority;
      set { var settings = Settings; settings.Priority = value; Settings = settings; }
    }

    /// <summary>
    /// The normalized part of the screen drawn to: X and Y from the top left, then width and height.
    /// Ignored with a TargetTexture.
    /// </summary>
    public Vector4 Rect
    {
      get => Settings.Rect;
      set { var settings = Settings; settings.Rect = value; Settings = settings; }
    }

    /// <summary>When the camera draws.</summary>
    public CameraRenderMode RenderMode
    {
      get => (CameraRenderMode)Settings.RenderMode;
      set { var settings = Settings; settings.RenderMode = (uint)value; Settings = settings; }
    }

    /// <summary>The whole post processing, as a copy: read, change, assign back.</summary>
    public PostProcessSettings PostProcess
    {
      get
      {
        PostProcessSettings value;
        unsafe { InternalCalls.Camera_GetPostProcess(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetPostProcess(UUID, &value); }
      }
    }

    /// <summary>The ray from the camera through a screen point.</summary>
    /// <param name="position">Window coordinates, like Input.MousePosition.</param>
    /// <returns>The ray.</returns>
    public Ray ScreenPointToRay(Vector2 position)
    {
      Ray ray;
      unsafe { InternalCalls.Camera_ScreenPointToRay(UUID, &ray, &position); }
      return ray;
    }

    /// <summary>
    /// Inverse of ScreenPointToRay.
    /// False, leaving screenPosition at default, if worldPosition is at or behind the camera.
    /// </summary>
    /// <param name="worldPosition">The point.</param>
    /// <param name="screenPosition">The result.</param>
    /// <returns>False if the point is at or behind the camera.</returns>
    public bool WorldToScreenPoint(Vector3 worldPosition, out Vector2 screenPosition)
    {
      Vector2 position;
      bool didProject;
      unsafe { didProject = InternalCalls.Camera_WorldToScreenPoint(UUID, &worldPosition, &position); }
      screenPosition = position;
      return didProject;
    }

    /// <summary>The camera node's local position.</summary>
    public Vector3 Position
    {
      get => Transform.Position;
      set => Transform.Position = value;
    }

    /// <summary>The camera node's local rotation.</summary>
    public Quaternion Rotation
    {
      get => Transform.Rotation;
      set => Transform.Rotation = value;
    }

    /// <summary>The direction the camera looks.</summary>
    public Vector3 Forward => Transform.Forward;

    /// <summary>The camera's right direction.</summary>
    public Vector3 Right => Transform.Right;

    /// <summary>The camera's up direction.</summary>
    public Vector3 Up => Transform.Up;

    /// <summary>Forward without its vertical part, normalized, for movement relative to the camera.</summary>
    public Vector3 FlatForward
    {
      get
      {
        var forward = Forward;
        forward.Y = 0.0f;
        return forward.Normalized();
      }
    }

    /// <summary>Right without its vertical part, normalized.</summary>
    public Vector3 FlatRight
    {
      get
      {
        var right = Right;
        right.Y = 0.0f;
        return right.Normalized();
      }
    }

    /// <summary>The screen size in pixels, which every screen camera's Rect divides.</summary>
    public Vector2 Viewport
    {
      get
      {
        Vector2 viewport;
        unsafe { InternalCalls.Camera_GetViewport(&viewport); }
        return viewport;
      }
    }

    /// <summary>
    /// Where the screen's top-left corner sits within the window: zero in a standalone build, nonzero in the editor's docked game view.
    /// Input.MousePosition() is in window space and canvas coordinates are in screen space, so subtract this before positioning UI at the mouse.
    /// </summary>
    public Vector2 ViewportOffset
    {
      get
      {
        Vector2 offset;
        unsafe { InternalCalls.Camera_GetViewportOffset(&offset); }
        return offset;
      }
    }

    private Components.Transform Transform => new Components.Transform { UUID = UUID };

    private CameraSettingsData Settings
    {
      get
      {
        CameraSettingsData value;
        unsafe { InternalCalls.Camera_GetSettings(UUID, &value); }
        return value;
      }
      set
      {
        unsafe { InternalCalls.Camera_SetSettings(UUID, &value); }
      }
    }

  } // class Camera

} // namespace Sbx.Core
