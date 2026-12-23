// SPDX-License-Identifier: MIT
using System;
using System.Reflection;
using System.Reflection.Emit;
using System.Runtime.InteropServices;

namespace WuWaEnhancer {
// PcResolutionIndex is an index into fullscreen modes. Until the menu takes
// ownership, keep the verified window size across the manager's automatic
// applies. An unlisted window also causes a -1 writeback outside Initialize.
public static class StartupResolution {
    const BindingFlags Instance=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Instance;
    const BindingFlags Static=BindingFlags.Public|BindingFlags.NonPublic|BindingFlags.Static;
    static FieldInfo original,owner;
    static MethodInfo get,current,set,apply;
    static Func<bool> windowed;
    static WindowedResolutions.Size preferred;
    static object point;
    static int display,resolution,start,loading,sync;
    static volatile bool finished;
    static bool applying;
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    delegate IntPtr StartupWindow();
    static StartupWindow window;

    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("kernel32.dll")] static extern uint GetCurrentProcessId();
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr handle,out uint pid);

    internal static void Finish() { if(!finished)finished=true; }

    public static bool KeepWindow(object manager,int function,int value,int reason) {
        if(finished || manager==null || (function!=display && function!=resolution))return false;
        bool automatic=reason==start || reason==loading;
        bool mode=function==display;
        if(mode ? (!automatic || value!=1) : (!automatic && !(reason==sync && value==-1)))return false;
        try {
            var handle=window();
            if(handle==IntPtr.Zero || GetWindowThreadProcessId(handle,out uint pid)!=GetCurrentThreadId() ||
                pid!=GetCurrentProcessId() || !ReferenceEquals(owner.GetValue(null),manager))return false;
            if(applying)return !mode;
            // For a display-mode apply the pending mode is authoritative. Unreal
            // can still report the previous fullscreen mode until the callback runs.
            if((!mode && !windowed()) || !WindowedResolutions.FitsDisplay(handle,preferred))return false;
            var settings=get.Invoke(null,null);
            if(settings==null)return false;
            if(!point.Equals(current.Invoke(settings,null))) {
                if(!automatic)return false;
                applying=true;
                try {
                    // ApplyDisplayMode calls ApplySettings itself. Only a separate
                    // resolution replay needs its own apply, without command-line overrides.
                    set.Invoke(settings,new[]{point});
                    if(!mode)apply.Invoke(settings,new object[]{false});
                } finally { applying=false; }
            }
            // Returning false from ApplyValue also prevents SaveValue from
            // persisting a stale or invalid index. Forward mode changes as usual.
            return !mode;
        } catch { return false; }
    }

    public static IntPtr Build(Type manager,int selection,IntPtr provider) {
        preferred=new WindowedResolutions.Size(selection>>16,selection&65535);
        if(!preferred.Valid || finished || manager?.FullName!="GameSettingsManager" || provider==IntPtr.Zero)return IntPtr.Zero;
        var assembly=manager.Assembly;
        var function=assembly.GetType("EFunction",true);
        var reason=assembly.GetType("EGameSettingsApplyReason",true);
        var method=manager.GetMethod("ApplyValue",Instance,null,new[]{function,typeof(int),reason},null);
        owner=manager.GetField("_instance",Static);
        if(owner?.FieldType!=manager || method?.ReturnType!=typeof(bool) || method.DeclaringType!=manager ||
           Enum.GetUnderlyingType(function)!=typeof(int) || Enum.GetUnderlyingType(reason)!=typeof(int))return IntPtr.Zero;
        display=(int)Enum.Parse(function,"DISPLAYMODE");
        resolution=(int)Enum.Parse(function,"RESOLUTION");
        start=(int)Enum.Parse(reason,"WhenGameStart");
        loading=(int)Enum.Parse(reason,"WhenLoading");
        sync=(int)Enum.Parse(reason,"AnyTime");
        var pair=assembly.GetType("GameSettingsDeviceRender",true)
            .GetMethod("GetResolutionByList",Instance,null,new[]{typeof(int)},null)?.ReturnType;
        if(pair?.FullName!="UnrealEngine.FIntPoint" || !pair.IsValueType)return IntPtr.Zero;
        var settings=pair.Assembly.GetType("UnrealEngine.UGameUserSettings",true);
        get=settings.GetMethod("GetGameUserSettings",Static,null,Type.EmptyTypes,null);
        current=settings.GetMethod("GetScreenResolution",Instance,null,Type.EmptyTypes,null);
        set=settings.GetMethod("SetScreenResolution",Instance,null,new[]{pair},null);
        apply=settings.GetMethod("ApplySettings",Instance,null,new[]{typeof(bool)},null);
        if(get?.ReturnType!=settings || current?.ReturnType!=pair ||
           set?.ReturnType!=typeof(void) || apply?.ReturnType!=typeof(void))return IntPtr.Zero;
        windowed=Presentation.WindowedModes.BindWindowed(pair);
        window=Marshal.GetDelegateForFunctionPointer<StartupWindow>(provider);
        point=Activator.CreateInstance(pair);
        pair.GetField("X",Instance).SetValue(point,preferred.width);
        pair.GetField("Y",Instance).SetValue(point,preferred.height);
        var module=AssemblyBuilder.DefineDynamicAssembly(new AssemblyName("WuWaEnhancer.Startup"),AssemblyBuilderAccess.Run)
            .DefineDynamicModule("Startup");
        var type=module.DefineType("Resolution",TypeAttributes.Public|TypeAttributes.Sealed);
        CameraBridge.GuardedEntry(type,method,0,typeof(StartupResolution).GetMethod(nameof(KeepWindow)),new[]{0,1,2,3},0);
        var wrapper=type.CreateTypeInfo();
        original=wrapper.GetField("Original0");
        return wrapper.GetMethod("Guard0").MethodHandle.GetFunctionPointer();
    }

    public static void SetOriginal(IntPtr address) { original.SetValue(null,address); }
}
}
