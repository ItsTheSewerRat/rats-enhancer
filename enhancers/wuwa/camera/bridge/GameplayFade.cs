// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Runtime.InteropServices;
using E = System.Linq.Expressions.Expression;

namespace WuWaEnhancer {
public static class GameplayFade {
    private const BindingFlags Members=BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic;
    private const string Reason="WuWaEnhancer.GameplayCameraFade";
    [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
    private delegate int Control(int request);
    private static readonly Control callback=Apply;
    private static Func<object> mainModel;
    private static Func<object,object> fight, logic, character, config;
    private static Func<object,bool> gameplay, headHidden, playerHidden, actorValid;
    private static Func<object,HashSet<string>> reasons;
    private static Func<object,IDictionary> adjustments;
    private static MethodInfo addReason,removeReason,updateFade;
    private static FieldInfo distanceSquared,startPitch;
    private static object fadeOwner;

    private static Func<object,T> Getter<T>(Type type,string name) {
        var obj=E.Parameter(typeof(object));
        return E.Lambda<Func<object,T>>(E.Convert(E.PropertyOrField(E.Convert(obj,type),name),typeof(T)),obj).Compile();
    }
    private static MethodInfo Method(Type type,string name,params Type[] args) =>
        type.GetMethod(name,Members,null,args,null) ?? throw new MissingMethodException(type.FullName,name);

    public static IntPtr Build(Type model) {
        if(model?.FullName!="CSharpScript.Game.Camera.CameraModel")return IntPtr.Zero;
        var singleton=E.Property(null,model.GetProperty("Instance"));
        var active=E.Property(singleton,"MainModel");
        mainModel=E.Lambda<Func<object>>(E.Condition(E.ReferenceEqual(singleton,E.Constant(null,model)),
            E.Constant(null,typeof(object)),E.Convert(active,typeof(object)))).Compile();
        var state=active.Type;
        var fightType=state.GetProperty("FightCamera").PropertyType;
        var camera=model.Assembly.GetType("FightCameraLogicComponent",true);
        fight=Getter<object>(state,"FightCamera");
        logic=Getter<object>(fightType,"LogicComponent");
        character=Getter<object>(camera,"Character");
        config=Getter<object>(camera,"CameraConfigController");
        var configType=camera.GetField("CameraConfigController",Members).FieldType;
        adjustments=Getter<IDictionary>(configType,"AdjustCameraTagMap");
        var obj=E.Parameter(typeof(object));
        var mode=E.Property(E.Convert(obj,state),"CameraMode");
        var modeType=Nullable.GetUnderlyingType(mode.Type) ?? mode.Type;
        gameplay=E.Lambda<Func<object,bool>>(E.Equal(mode,E.Convert(
            E.Constant(Enum.Parse(modeType,"LockOn")),mode.Type)),obj).Compile();
        headHidden=Getter<bool>(state,"ViewHideHeadEnabled");
        playerHidden=E.Lambda<Func<object,bool>>(E.NotEqual(E.Field(E.Convert(obj,state),"HidePlayerEntityId"),E.Constant(0)),obj).Compile();
        reasons=Getter<HashSet<string>>(camera,"DitherDisableReasons");
        addReason=Method(camera,"AddDitherDisableReason",typeof(string));
        removeReason=Method(camera,"RemoveDitherDisableReason",typeof(string));
        updateFade=Method(camera,"UpdateCharacterDitherEffect");
        distanceSquared=camera.GetField("StartHideDistSquared",Members);
        startPitch=camera.GetField("StartHidePitch",Members);
        if(distanceSquared?.FieldType!=typeof(float) || startPitch?.FieldType!=typeof(float))return IntPtr.Zero;
        var actorType=camera.GetField("Character",Members).FieldType;
        actorValid=E.Lambda<Func<object,bool>>(E.Call(E.Convert(obj,actorType),Method(actorType,"IsValid")),obj).Compile();
        return Marshal.GetFunctionPointerForDelegate(callback);
    }

    private static void SetReason(object wanted) {
        if(fadeOwner!=null && !ReferenceEquals(wanted,fadeOwner)) {
            removeReason.Invoke(fadeOwner,new object[]{Reason});
            fadeOwner=null;
        }
        if(wanted==null || reasons(wanted).Contains(Reason))return;
        // Let the game's own updater check actor validity, competing disable
        // reasons and special states. Neutralize just its two fade triggers
        // for this one synchronous call so an existing proximity fade clears.
        object distance=distanceSquared.GetValue(wanted),pitch=startPitch.GetValue(wanted);
        try {
            distanceSquared.SetValue(wanted,0f);
            startPitch.SetValue(wanted,float.MaxValue);
            updateFade.Invoke(wanted,null);
        } finally {distanceSquared.SetValue(wanted,distance);startPitch.SetValue(wanted,pitch);}
        fadeOwner=wanted;
        addReason.Invoke(wanted,new object[]{Reason});
    }

    private static int Apply(int request) {
        try {
            var model=request!=0?mainModel():null;
            var entity=model!=null?fight(model):null;
            var camera=entity!=null?logic(entity):null;
            var actor=camera!=null?character(camera):null;
            var cfg=actor!=null && actorValid(actor)?config(camera):null;
            bool ordinary=cfg!=null && gameplay(model) && !playerHidden(model) && !headHidden(model) && adjustments(cfg).Count==0;
            SetReason(ordinary?camera:null);
            return ordinary?1:0;
        } catch {return -1;}
    }
}
}
