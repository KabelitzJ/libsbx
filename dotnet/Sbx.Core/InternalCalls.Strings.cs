using Sbx.Managed.Interop;
using Sbx.Core.Math;

namespace Sbx.Core
{

  internal static unsafe partial class InternalCalls
  {

    // Wrappers over every internal call that passes or returns a string. Strings cross as CoTaskMem copies: these free the
    // copies they pass once the call returns (native code only borrows arguments) and the ones native code returns once read.
    internal static class Strings
    {

      internal static void Log_LogMessage(Logger.Level p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Log_LogMessage(p0, n1);
      }

      internal static void Scripting_AttachScript(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Scripting_AttachScript(p0, n1);
      }

      internal static NativeInstance<object> Scripting_GetInstance(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Scripting_GetInstance(p0, n1);
      }

      internal static string? Tag_GetTag(ulong p0)
      {
        return NativeString.Take(InternalCalls.Tag_GetTag(p0));
      }

      internal static void Tag_SetTag(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Tag_SetTag(p0, n1);
      }

      internal static string? Animator_GetCurrentStateName(ulong p0)
      {
        return NativeString.Take(InternalCalls.Animator_GetCurrentStateName(p0));
      }

      internal static string? Animator_GetLayerStateName(ulong p0, int p1)
      {
        return NativeString.Take(InternalCalls.Animator_GetLayerStateName(p0, p1));
      }

      internal static string? AnimationEvent_GetName()
      {
        return NativeString.Take(InternalCalls.AnimationEvent_GetName());
      }

      internal static string? AnimationEvent_GetStringParameter()
      {
        return NativeString.Take(InternalCalls.AnimationEvent_GetStringParameter());
      }

      internal static string? AnimationEvent_GetClipName()
      {
        return NativeString.Take(InternalCalls.AnimationEvent_GetClipName());
      }

      internal static void Animator_SetIKPosition(ulong p0, string? p1, Vector3* p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetIKPosition(p0, n1, p2);
      }

      internal static void Animator_SetIKRotation(ulong p0, string? p1, Quaternion* p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetIKRotation(p0, n1, p2);
      }

      internal static void Animator_SetIKHint(ulong p0, string? p1, Vector3* p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetIKHint(p0, n1, p2);
      }

      internal static void Animator_ClearIKHint(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_ClearIKHint(p0, n1);
      }

      internal static void Animator_SetIKWeights(ulong p0, string? p1, float p2, float p3)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetIKWeights(p0, n1, p2, p3);
      }

      internal static void Animator_SetFootPlacement(ulong p0, string? p1, bool p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetFootPlacement(p0, n1, p2);
      }

      internal static bool Animator_GetJointPosition(ulong p0, string? p1, Vector3* p2)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Animator_GetJointPosition(p0, n1, p2);
      }

      internal static int Animator_GetLayerIndex(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Animator_GetLayerIndex(p0, n1);
      }

      internal static void Animator_SetFloat(ulong p0, string? p1, float p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetFloat(p0, n1, p2);
      }

      internal static void Animator_SetBool(ulong p0, string? p1, bool p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetBool(p0, n1, p2);
      }

      internal static void Animator_SetInt(ulong p0, string? p1, int p2)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetInt(p0, n1, p2);
      }

      internal static void Animator_SetTrigger(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.Animator_SetTrigger(p0, n1);
      }

      internal static float Animator_GetFloat(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Animator_GetFloat(p0, n1);
      }

      internal static bool Animator_GetBool(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Animator_GetBool(p0, n1);
      }

      internal static int Animator_GetInt(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.Animator_GetInt(p0, n1);
      }

      internal static ulong Node_FindByName(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Node_FindByName(n0);
      }

      internal static ulong Node_Create(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Node_Create(n0);
      }

      internal static ulong Node_InstantiatePrefab(string? p0, ulong p1)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Node_InstantiatePrefab(n0, p1);
      }

      internal static void Scene_Save(string? p0)
      {
        using var n0 = (NativeString)p0;
        InternalCalls.Scene_Save(n0);
      }

      internal static uint Scene_LoadByName(string? p0, uint p1, uint* p2)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Scene_LoadByName(n0, p1, p2);
      }

      internal static uint Scene_LoadAsyncByName(string? p0, uint p1, uint* p2)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Scene_LoadAsyncByName(n0, p1, p2);
      }

      internal static uint Scene_FindByName(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Scene_FindByName(n0);
      }

      internal static uint Scene_FindByPath(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Scene_FindByPath(n0);
      }

      internal static string? Scene_GetName(uint p0)
      {
        return NativeString.Take(InternalCalls.Scene_GetName(p0));
      }

      internal static string? Scene_GetPath(uint p0)
      {
        return NativeString.Take(InternalCalls.Scene_GetPath(p0));
      }

      internal static void ParticleEffect_Load(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.ParticleEffect_Load(p0, n1);
      }

      internal static ulong AudioClip_Load(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.AudioClip_Load(n0);
      }

      internal static string? AudioSource_GetOutputGroup(ulong p0)
      {
        return NativeString.Take(InternalCalls.AudioSource_GetOutputGroup(p0));
      }

      internal static bool AudioSource_SetOutputGroup(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        return InternalCalls.AudioSource_SetOutputGroup(p0, n1);
      }

      internal static bool Audio_SetMixerGroupVolume(string? p0, float p1)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Audio_SetMixerGroupVolume(n0, p1);
      }

      internal static float Audio_GetMixerGroupVolume(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Audio_GetMixerGroupVolume(n0);
      }

      internal static void Audio_ResetMixerGroupVolume(string? p0)
      {
        using var n0 = (NativeString)p0;
        InternalCalls.Audio_ResetMixerGroupVolume(n0);
      }

      internal static string? Input_GetKeyLabel(KeyCode p0)
      {
        return NativeString.Take(InternalCalls.Input_GetKeyLabel(p0));
      }

      internal static string? Input_GetGamepadName(int p0)
      {
        return NativeString.Take(InternalCalls.Input_GetGamepadName(p0));
      }

      internal static Bool32 Input_AddGamepadMappings(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Input_AddGamepadMappings(n0);
      }

      internal static string? InputEvent_GetDisplayString(NativeInputEvent* p0)
      {
        return NativeString.Take(InternalCalls.InputEvent_GetDisplayString(p0));
      }

      internal static Bool32 InputMap_AddAction(string? p0, float p1)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.InputMap_AddAction(n0, p1);
      }

      internal static string? InputMap_GetActionName(int p0)
      {
        return NativeString.Take(InternalCalls.InputMap_GetActionName(p0));
      }

      internal static bool Terrain_Load(string? p0, float p1, float p2)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Terrain_Load(n0, p1, p2);
      }

      internal static ulong Mesh_Load(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Mesh_Load(n0);
      }

      internal static string? Project_GetAssetsDirectory()
      {
        return NativeString.Take(InternalCalls.Project_GetAssetsDirectory());
      }

      internal static ulong Texture_Load(string? p0, uint p1)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Texture_Load(n0, p1);
      }

      internal static ulong RenderTexture_Load(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.RenderTexture_Load(n0);
      }

      internal static bool Debug_WritePng(string? p0, uint p1, uint p2, byte* p3)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Debug_WritePng(n0, p1, p2, p3);
      }

      internal static ulong Font_Load(string? p0)
      {
        using var n0 = (NativeString)p0;
        return InternalCalls.Font_Load(n0);
      }

      internal static void UIImage_LoadSprite(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIImage_LoadSprite(p0, n1);
      }

      internal static string? UIText_GetText(ulong p0)
      {
        return NativeString.Take(InternalCalls.UIText_GetText(p0));
      }

      internal static void UIText_SetText(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIText_SetText(p0, n1);
      }

      internal static void UIText_LoadFont(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIText_LoadFont(p0, n1);
      }

      internal static string? UIInputField_GetText(ulong p0)
      {
        return NativeString.Take(InternalCalls.UIInputField_GetText(p0));
      }

      internal static void UIInputField_SetText(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIInputField_SetText(p0, n1);
      }

      internal static string? UIInputField_GetPlaceholder(ulong p0)
      {
        return NativeString.Take(InternalCalls.UIInputField_GetPlaceholder(p0));
      }

      internal static void UIInputField_SetPlaceholder(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIInputField_SetPlaceholder(p0, n1);
      }

      internal static string? UIDropdown_GetOptions(ulong p0)
      {
        return NativeString.Take(InternalCalls.UIDropdown_GetOptions(p0));
      }

      internal static void UIDropdown_SetOptions(ulong p0, string? p1)
      {
        using var n1 = (NativeString)p1;
        InternalCalls.UIDropdown_SetOptions(p0, n1);
      }
    }

  }

}
