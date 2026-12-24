// SPDX-License-Identifier: MIT
using System;
using System.Collections;
using System.Collections.Generic;
using System.Reflection;
using System.Reflection.Emit;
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
    private static object fadeOwner,npcOwner;
    private static Func<object,object> collision;
    private static Action<object> lockNpc,unlockNpc;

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
        try {
            var owner=camera.GetField("CameraCollision",Members).FieldType;
            var kind=model.Assembly.GetType("CSharpScript.Game.Camera.ENpcDitherLockType",true);
            var handler=owner.GetField("NpcDitherLockingHandler",Members).FieldType;
            // WuWa stores independent lock reasons in a set. Never take either
            // of the game's sequence or level-event locks as our own.
            if(owner.FullName=="CSharpScript.Game.Camera.CameraCollision" && Enum.GetUnderlyingType(kind)==typeof(int)
                && !Enum.IsDefined(kind,-1) && handler.IsGenericType && handler.GetGenericArguments()[0]==kind
                && handler.GetGenericTypeDefinition().FullName=="CSharpScript.Core.Utils.LockingHandler.UniqueLockingHandler`1"
                && handler.GetField("LockSet",Members).FieldType==typeof(HashSet<>).MakeGenericType(kind)) {
                Action<object> Bind(string name) {
                    var method=Method(owner,name,kind);
                    if(method.ReturnType!=typeof(void))throw new InvalidOperationException();
                    return E.Lambda<Action<object>>(E.Call(E.Convert(obj,owner),method,E.Constant(Enum.ToObject(kind,-1))),obj).Compile();
                }
                lockNpc=Bind("LockCameraNpcDither");
                unlockNpc=Bind("UnlockCameraNpcDither");
                collision=Getter<object>(camera,"CameraCollision");
            }
        } catch {collision=null;}
        return Marshal.GetFunctionPointerForDelegate(callback);
    }

    // The two photo cameras calculate their own opacity, independently of
    // FightCameraLogicComponent. Neither calculator handles explicit hiding.
    private static readonly FieldInfo[] photoOriginal=new FieldInfo[2];
    private static int photoThread;
    public static bool SuppressPhotoFade()=>photoThread!=0 && photoThread==Environment.CurrentManagedThreadId;

    public static IntPtr BuildPhoto(Type owner,int index) {
        const string component="CSharpScript.Game.Camera.FightCameraController.SpecialGameplay.PhotoCameraCharacterComponent";
        if(owner==null || index<0 || index>1 || owner.FullName!=(index==0?component:"TsPhotographer"))return IntPtr.Zero;
        var actor=owner.Assembly.GetType("TsBaseCharacter",true);
        var method=index==0
            ?Method(owner,"ComputePlayerDither",owner.Assembly.GetType("AkiClient.Game.Aki.Data.Camera.PhotoCamera.BP_PhotoCameraConfig_C",true),
                actor,typeof(float),typeof(float),typeof(float))
            :Method(owner,"GetCharacterDither",actor,typeof(double),typeof(float));
        if(method.DeclaringType!=owner || method.ReturnType!=(index==0?typeof(float):typeof(double)))return IntPtr.Zero;
        var module=AssemblyBuilder.DefineDynamicAssembly(new AssemblyName("WuWaEnhancer.Photo"+index),AssemblyBuilderAccess.Run)
            .DefineDynamicModule("Photo");
        var type=module.DefineType("PhotoFade",TypeAttributes.Public|TypeAttributes.Sealed);
        CameraBridge.GuardedEntry(type,method,index,typeof(GameplayFade).GetMethod(nameof(SuppressPhotoFade)),Array.Empty<int>(),1);
        var wrapper=type.CreateTypeInfo();
        photoOriginal[index]=wrapper.GetField("Original"+index);
        return wrapper.GetMethod("Guard"+index).MethodHandle.GetFunctionPointer();
    }

    public static void SetPhotoOriginal(int index,IntPtr address)=>photoOriginal[index].SetValue(null,address);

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
        photoThread=(request&1)!=0?Environment.CurrentManagedThreadId:0;
        try {
            var model=request!=0?mainModel():null;
            var entity=model!=null?fight(model):null;
            var camera=entity!=null?logic(entity):null;
            var actor=camera!=null?character(camera):null;
            var cfg=actor!=null && actorValid(actor)?config(camera):null;
            bool ordinary=cfg!=null && gameplay(model) && !playerHidden(model) && !headHidden(model) && adjustments(cfg).Count==0;
            bool npc=(request&2)!=0;
            var wanted=npc && ordinary && collision!=null?collision(camera):null;
            if(npcOwner!=null && !ReferenceEquals(wanted,npcOwner)) {
                unlockNpc(npcOwner);
                npcOwner=null;
            }
            if(wanted!=null && npcOwner==null) {
                lockNpc(wanted);
                npcOwner=wanted;
            }
            SetReason(ordinary && (request&1)!=0?camera:null);
            return npc && collision==null?2:0;
        } catch {return -1;}
    }
}
}
