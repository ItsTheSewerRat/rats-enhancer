// SPDX-License-Identifier: MIT
using System;
using System.Reflection;
using System.Reflection.Emit;
using System.Linq.Expressions;
using System.Threading;
using System.Runtime.InteropServices;

namespace WuWaEnhancer {
public static class CameraBridge {
    private sealed class Options {
        public bool Motion, Prevent, Fov, DisableSkill, Limits, Orbit;
        public float Near, Far, NormalFov, MinZoom, MaxZoom, NearOrbit, FarOrbit;
        public IntPtr Takeover; public uint Thread; public int ManualRevision;
    }
    private static Options options = new Options();
    private static readonly WeakReference owner = new WeakReference(null), manualOwner = new WeakReference(null);
    private static float manualDistance, tiltMin, tiltMax, appliedOrbit;
    private static readonly WeakReference limitsOwner=new WeakReference(null);
    private static bool manualActive;
    private static int manualRevision;
    private static uint transformSerial;
    public static void Configure(bool motion, bool prevent, bool fov, float near, float far,
            float normalFov, bool disableSkill, bool limits, float minZoom, float maxZoom, uint thread, bool orbit=false, float nearOrbit=0, float farOrbit=0, IntPtr takeover=default(IntPtr)) {
        var old=Volatile.Read(ref options);
        Volatile.Write(ref options, new Options { ManualRevision=old.ManualRevision+((old.Prevent!=prevent || old.Limits!=limits || (limits && (old.MinZoom!=minZoom || old.MaxZoom!=maxZoom)))?1:0), Motion=motion, Prevent=prevent, Fov=fov, DisableSkill=disableSkill, Near=near, Far=far,
            Takeover=takeover, Orbit=orbit, NearOrbit=nearOrbit, FarOrbit=farOrbit, NormalFov=normalFov, Limits=limits, MinZoom=minZoom, MaxZoom=maxZoom, Thread=thread });
    }
    [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
    private static bool Finite(float value) => !float.IsNaN(value) && !float.IsInfinity(value);
    private static float Clamp(float value,float min,float max) => Math.Max(min,Math.Min(max,value));
    private static Func<object,object> current, desired, rotation, actor, inputCamera, component, cameraOffset, sequenceFightCamera, modifierCamera, zoomReturn;
    private static Func<object,float> arm, pitch, baseMin, baseMax, zoom, distance, baseFov, baseOffsetX, viewMin, viewMax;
    private static Func<object,double> offsetX;
    private static Action<object,double> setOffsetX;
    private static Func<object,bool> gravity, inputAllowed, modifiedArm, modifiedZoom, scripted, tiltScripted, gameplay, automaticModifier;
    private static Action<object,bool> setModifiedArm, setModifiedZoom;
    private static Func<object,object,float> armWithSetting;
    private static Action<object,float> setArm, setPitch, setZoom, setRenderedFov, setViewMin, setViewMax, setReturnDistance;
    private static Action<object,object> setRotation, restoreRotation;
    private static readonly Action<object,float>[] originals = new Action<object,float>[3];
    private static readonly IntPtr[] entries = new IntPtr[6];
    private static readonly Type[] targets = new Type[6];
    private static readonly FieldInfo[] originalPointers = new FieldInfo[6];

    // Compile typed metadata access once. No reflection, allocations or metadata scans in camera callbacks.
    private static MemberExpression Member(Expression instance, string name) {
        const BindingFlags flags=BindingFlags.Instance|BindingFlags.Public|BindingFlags.NonPublic;
        return Expression.MakeMemberAccess(instance, (MemberInfo)instance.Type.GetField(name,flags) ?? instance.Type.GetProperty(name,flags)
            ?? throw new MissingMemberException(instance.Type.Name,name));
    }
    private static Func<object,T> Read<T>(Type type,string name) {
        var obj=Expression.Parameter(typeof(object));
        var member=Member(Expression.Convert(obj,type),name);
        if(typeof(T)!=typeof(object) && member.Type!=typeof(T))throw new InvalidOperationException("Camera field type: "+name);
        return Expression.Lambda<Func<object,T>>(Expression.Convert(member,typeof(T)),obj).Compile();
    }
    private static Action<object,T> Write<T>(Type type,string name) {
        var obj=Expression.Parameter(typeof(object));var value=Expression.Parameter(typeof(T));
        return Expression.Lambda<Action<object,T>>(Expression.Assign(Member(Expression.Convert(obj,type),name),value),obj,value).Compile();
    }
    private static Func<object,T> Call<T>(Type type,string name) {
        var obj=Expression.Parameter(typeof(object));
        return Expression.Lambda<Func<object,T>>(Expression.Call(Expression.Convert(obj,type),type.GetMethod(name,Type.EmptyTypes)
            ?? throw new MissingMethodException(type.Name,name)),obj).Compile();
    }
    private static void ManualTarget(object camera, object view, Options config) {
        if(!config.Prevent){manualActive=false;return;}
        if(!manualActive || manualRevision!=config.ManualRevision || !ReferenceEquals(manualOwner.Target,camera)) {
            manualDistance=Clamp(armWithSetting(camera,view)*zoom(view),config.Limits?config.MinZoom:baseMin(camera),config.Limits?config.MaxZoom:baseMax(camera));
            manualOwner.Target=camera;manualActive=true;manualRevision=config.ManualRevision;
        }
    }
    private static void SetLimits(object camera,float min,float max) {
        var view=current(camera);var wanted=desired(camera);
        if(viewMin(view)!=min)setViewMin(view,min);if(viewMax(view)!=max)setViewMax(view,max);
        if(viewMin(wanted)!=min)setViewMin(wanted,min);if(viewMax(wanted)!=max)setViewMax(wanted,max);
    }
    // Publish only transitions. Native asset restoration uses the existing game-thread tick.
    private static bool YieldCamera(object camera, Options config) {
        if(config.Takeover==IntPtr.Zero)return false;
        bool active=scripted(camera);
        int state=active?1:0;
        if(Marshal.ReadInt32(config.Takeover)!=state)Marshal.WriteInt32(config.Takeover,state);
        return active;
    }
    public static void UpdateLimits(object camera) {
        var config=Volatile.Read(ref options);
        if(GetCurrentThreadId()!=config.Thread)return;
        bool yield=YieldCamera(camera,config);
        var previous=limitsOwner.Target;
        if(previous!=null && (yield || !config.Limits || !ReferenceEquals(previous,camera))) {
            SetLimits(previous,baseMin(previous),baseMax(previous));limitsOwner.Target=null;
        }
        if(yield || !config.Limits || !gameplay(camera) || !Finite(config.MinZoom) || !Finite(config.MaxZoom)
                || config.MinZoom<=0 || config.MaxZoom<=config.MinZoom)return;
        SetLimits(camera,config.MinZoom,config.MaxZoom);
        if(!ReferenceEquals(previous,camera))limitsOwner.Target=camera;
    }
    public static void Input(object input,float seconds) {
        var config=Volatile.Read(ref options);
        if(!config.Prevent || GetCurrentThreadId()!=config.Thread){originals[1](input,seconds);return;}
        var camera=inputCamera(input);var view=current(camera);var wanted=desired(camera);
        bool automatic=automaticModifier(camera);
        if(scripted(camera) || !inputAllowed(input) || (!automatic && (modifiedArm(camera) || modifiedZoom(camera)))
                || (!config.Limits && baseMax(camera)<=baseMin(camera))) {
            originals[1](input,seconds);return;
        }
        ManualTarget(camera,view,config);
        float scale=armWithSetting(camera,view),saved=zoom(wanted);
        if(!Finite(scale) || scale<=0 || !Finite(saved)){originals[1](input,seconds);return;}
        float start=manualDistance/scale,finalZoom=saved;
        bool savedArm=modifiedArm(camera),savedZoom=modifiedZoom(camera);
        try {
            setZoom(wanted,start);
            if(automatic){setModifiedArm(camera,false);setModifiedZoom(camera,false);}
            originals[1](input,seconds);
            float delta=(zoom(wanted)-start)*scale;
            finalZoom=start;
            if(Finite(delta) && delta!=0) {
                manualDistance=Clamp(manualDistance+delta,config.Limits?config.MinZoom:baseMin(camera),config.Limits?config.MaxZoom:baseMax(camera));
                finalZoom=manualDistance/scale;
            }
        } finally {
            setZoom(wanted,finalZoom);
            if(automatic){setModifiedArm(camera,savedArm || modifiedArm(camera));setModifiedZoom(camera,savedZoom || modifiedZoom(camera));}
        }
    }
    public static void Transform(object camera,float seconds) {
        var config=Volatile.Read(ref options);
        appliedOrbit=0;
        if((!config.Orbit && !config.Motion && !config.Prevent && !config.Fov && !config.DisableSkill) || GetCurrentThreadId()!=config.Thread){originals[0](camera,seconds);return;}
        bool preserve=scripted(camera);
        if(preserve && (config.Takeover!=IntPtr.Zero || (!config.Motion && !config.Orbit) || tiltScripted(camera))){originals[0](camera,seconds);return;}
        var view=current(camera);float saved=arm(camera),lo=config.Limits?config.MinZoom:baseMin(camera),hi=config.Limits?config.MaxZoom:baseMax(camera);
        if(!Finite(saved) || !Finite(lo) || !Finite(hi) || hi<lo || lo<0 || !Finite(seconds)){originals[0](camera,seconds);return;}
        if(!preserve)ManualTarget(camera,view,config);
        // Mount sprint uses a valid fixed-distance range (min == max). Keep the last
        // non-degenerate range for tilt; never carry it across camera owners.
        if(!ReferenceEquals(owner.Target,camera)){tiltMin=0;tiltMax=0;owner.Target=camera;}
        if(hi>lo){tiltMin=lo;tiltMax=hi;}
        bool prevent=config.Prevent && !preserve;
        var offset=prevent?cameraOffset(view):null;
        double savedOffset=prevent?offsetX(offset):0;
        var orbitRotation=config.Orbit && !tiltScripted(camera) && gravity(camera)?rotation(view):null;
        float originalPitch=orbitRotation!=null?pitch(orbitRotation):0;
        if(orbitRotation!=null && Finite(originalPitch) && tiltMax>tiltMin) {
            float requested=prevent?manualDistance:saved;
            float angle=config.NearOrbit+(config.FarOrbit-config.NearOrbit)*Clamp((requested-tiltMin)/(tiltMax-tiltMin),0,1);
            if(Finite(angle))appliedOrbit=Clamp(originalPitch+angle,-89.9f,89.9f)-originalPitch;
        }
        try {
            // Camera modifiers can also dolly along the view axis without changing arm length.
            if(prevent)setOffsetX(offset,baseOffsetX(camera));
            if(prevent)setArm(camera,manualDistance);
            // Orbit before the native transform so collision tests the adjusted camera arm.
            if(appliedOrbit!=0)setPitch(orbitRotation,originalPitch+appliedOrbit);
            originals[0](camera,seconds); // Native collision still owns the camera position.
            if(prevent) {
                // A finished sequence can leave different current/desired arm lengths.
                // Restore the user's distance in each view's native zoom representation.
                var wanted=desired(camera);float currentScale=armWithSetting(camera,view),desiredScale=armWithSetting(camera,wanted);
                if(Finite(currentScale) && currentScale>0 && Finite(desiredScale) && desiredScale>0) {
                    float currentZoom=manualDistance/currentScale,desiredZoom=manualDistance/desiredScale;
                    if(Finite(currentZoom) && Finite(desiredZoom)) {
                        if(zoom(view)!=currentZoom)setZoom(view,currentZoom);
                        if(zoom(wanted)!=desiredZoom)setZoom(wanted,desiredZoom);
                    }
                }
            }
            ++transformSerial;
        } finally {
            if(prevent){setArm(camera,saved);setOffsetX(offset,savedOffset);}
            if(appliedOrbit!=0) {
                setPitch(orbitRotation,originalPitch);
                // Native transform copies its pitch into the next frame's input caches.
                restoreRotation(camera,orbitRotation);
            }
        }
    }
    public static void Fov(object camera,float seconds) {
        UpdateLimits(camera);
        var config=Volatile.Read(ref options);
        if(config.Prevent && GetCurrentThreadId()==config.Thread && manualActive
                && manualRevision==config.ManualRevision && ReferenceEquals(manualOwner.Target,camera) && !(config.Takeover!=IntPtr.Zero?scripted(camera):tiltScripted(camera))) {
            var returning=zoomReturn(camera);
            if(returning!=null && Finite(manualDistance) && manualDistance>0)setReturnDistance(returning,manualDistance);
        }
        uint serial=transformSerial;
        originals[2](camera,seconds); // OnAfterTick finishes native gameplay camera adjustments first.
        seconds*=.001f;
        config=Volatile.Read(ref options);
        if(serial==transformSerial || GetCurrentThreadId()!=config.Thread)return; // No ordinary gameplay transform (e.g. cutscene).
        if((config.Motion || config.Orbit) && !(config.Takeover!=IntPtr.Zero?scripted(camera):tiltScripted(camera)) && gravity(camera)) {
            float actual=distance(camera),lo=tiltMin,hi=tiltMax;
            if(Finite(actual) && Finite(lo) && Finite(hi) && hi>lo) {
                float offset=config.Motion?config.Near+(config.Far-config.Near)*Clamp((actual-lo)/(hi-lo),0,1):0;
                var rot=rotation(current(camera));float savedPitch=pitch(rot);var targetActor=actor(camera);
                if((offset!=0 || appliedOrbit!=0) && targetActor!=null && Finite(savedPitch)) {
                    try {setPitch(rot,Clamp(savedPitch+appliedOrbit+offset,-89.9f,89.9f));setRotation(targetActor,rot);}
                    finally {setPitch(rot,savedPitch);}
                }
            }
        }
        if(scripted(camera) || (!config.Prevent && (!config.Fov || config.NormalFov==0)))return;
        var cameraActor=actor(camera);if(cameraActor==null)return;
        float target=config.Fov && config.NormalFov>0?config.NormalFov:baseFov(camera);
        if(Finite(target) && target>=5 && target<=170)setRenderedFov(component(cameraActor),target);
    }
    public static bool SuppressSequence(object sequence,int? entity,long? skill) {
        var config=Volatile.Read(ref options);
        return config.DisableSkill && GetCurrentThreadId()==config.Thread && entity.HasValue && skill.HasValue && skill.Value!=0
            && owner.Target!=null && ReferenceEquals(sequenceFightCamera(sequence),owner.Target);
    }
    public static bool SuppressModifier(object controller,object animation) {
        var config=Volatile.Read(ref options);
        var camera=modifierCamera(controller);
        return config.DisableSkill && GetCurrentThreadId()==config.Thread && animation!=null && camera!=null
            && ReferenceEquals(camera,owner.Target) && gameplay(camera);
    }
    // Forward all arguments through managed calli unchanged unless the guard handles the call.
    internal static void GuardedEntry(TypeBuilder type,MethodInfo method,int index,MethodInfo guard,int[] args,int rejected) {
        var parameters=method.GetParameters();var types=new Type[parameters.Length+1];types[0]=method.DeclaringType;
        for(int i=0;i<parameters.Length;++i)types[i+1]=parameters[i].ParameterType;
        var entry=type.DefineMethod("Guard"+index,MethodAttributes.Public|MethodAttributes.Static,method.ReturnType,types);
        var pointer=type.DefineField("Original"+index,typeof(IntPtr),FieldAttributes.Public|FieldAttributes.Static);
        var il=entry.GetILGenerator();var forward=il.DefineLabel();
        foreach(int argument in args)il.Emit(OpCodes.Ldarg,(short)argument);
        il.Emit(OpCodes.Call,guard);il.Emit(OpCodes.Brfalse,forward);
        if(method.ReturnType==typeof(float))il.Emit(OpCodes.Ldc_R4,(float)rejected);
        else if(method.ReturnType==typeof(double))il.Emit(OpCodes.Ldc_R8,(double)rejected);
        else il.Emit(OpCodes.Ldc_I4,rejected);
        il.Emit(OpCodes.Ret);
        il.MarkLabel(forward);for(short i=0;i<types.Length;++i)il.Emit(OpCodes.Ldarg,i);
        il.Emit(OpCodes.Ldsfld,pointer);il.Emit(OpCodes.Conv_I);
        il.EmitCalli(OpCodes.Calli,CallingConventions.Standard,method.ReturnType,types,null);il.Emit(OpCodes.Ret);
    }
    public static IntPtr Build(Type camera) {
        if(entries[0]!=IntPtr.Zero || camera==null || camera.Name!="FightCameraLogicComponent")return IntPtr.Zero;
        var view=Member(Expression.Parameter(camera),"CurrentCamera").Type;
        var rot=Member(Expression.Parameter(view),"ArmRotation").Type;
        var actorType=Member(Expression.Parameter(camera),"CameraActor").Type;
        var lens=Member(Expression.Parameter(actorType),"CameraComponent").Type;
        var input=camera.Assembly.GetType("CameraInputController",true);
        current=Read<object>(camera,"CurrentCamera");desired=Read<object>(camera,"DesiredCamera");rotation=Read<object>(view,"ArmRotation");actor=Read<object>(camera,"CameraActor");
        component=Read<object>(actorType,"CameraComponent");inputCamera=Read<object>(input,"Camera");
        arm=Read<float>(camera,"TempArmLength");setArm=Write<float>(camera,"TempArmLength");pitch=Read<float>(rot,"Pitch");setPitch=Write<float>(rot,"Pitch");
        baseMin=Read<float>(camera,"MinArmLength");baseMax=Read<float>(camera,"MaxArmLength");
        viewMin=Read<float>(view,"MinArmLength");viewMax=Read<float>(view,"MaxArmLength");
        setViewMin=Write<float>(view,"MinArmLength");setViewMax=Write<float>(view,"MaxArmLength");
        zoom=Read<float>(view,"ZoomModifier");setZoom=Write<float>(view,"ZoomModifier");distance=Read<float>(camera,"FinalCameraDistance");
        cameraOffset=Read<object>(view,"CameraOffset");
        var offsetType=Member(Expression.Parameter(view),"CameraOffset").Type;
        offsetX=Read<double>(offsetType,"X");setOffsetX=Write<double>(offsetType,"X");baseOffsetX=Read<float>(camera,"CameraOffsetX");
        gravity=Call<bool>(camera,"IsInNormalGravityMode");
        modifiedArm=Read<bool>(camera,"IsModifiedArmLength");modifiedZoom=Read<bool>(camera,"IsModifiedZoomModifier");
        setModifiedArm=Write<bool>(camera,"IsModifiedArmLength");setModifiedZoom=Write<bool>(camera,"IsModifiedZoomModifier");
        baseFov=Read<float>(camera,"Fov");setRenderedFov=Write<float>(lens,"FieldOfView");
        var inputObject=Expression.Parameter(typeof(object));
        var inputInstance=Expression.Convert(inputObject,input);
        var handle=Member(Member(inputInstance,"Camera"),"CharacterEntityHandle");
        inputAllowed=Expression.Lambda<Func<object,bool>>(Expression.AndAlso(
            Expression.AndAlso(Expression.NotEqual(handle,Expression.Constant(null,handle.Type)),Member(handle,"IsInit")),
            Expression.AndAlso(Member(Member(inputInstance,"InputEnable"),"Active"),
                Expression.Equal(Member(Member(inputInstance,"ArmLengthBlockSet"),"Count"),Expression.Constant(0)))),inputObject).Compile();
        var obj=Expression.Parameter(typeof(object));var cameraView=Expression.Parameter(typeof(object));
        armWithSetting=Expression.Lambda<Func<object,object,float>>(Expression.Call(Expression.Convert(obj,camera),
            camera.GetMethod("GetArmLengthWithSetting",new[]{view}) ?? throw new MissingMethodException("GetArmLengthWithSetting"),
            Expression.Convert(cameraView,view)),obj,cameraView).Compile();
        MethodInfo restore=null;
        foreach(var method in camera.GetMethods(BindingFlags.Instance|BindingFlags.Public)) {
            if(method.Name!="SetRotationInternal" || method.ReturnType!=typeof(void))continue;
            var restoreParameters=method.GetParameters();
            if(restoreParameters.Length!=1 || !restoreParameters[0].ParameterType.IsInterface || !restoreParameters[0].ParameterType.IsAssignableFrom(rot))continue;
            if(restore!=null)throw new AmbiguousMatchException("SetRotationInternal");
            restore=method;
        }
        if(restore==null)throw new MissingMethodException(camera.Name,"SetRotationInternal");
        var restoreCamera=Expression.Parameter(typeof(object));var restoreValue=Expression.Parameter(typeof(object));
        restoreRotation=Expression.Lambda<Action<object,object>>(Expression.Call(Expression.Convert(restoreCamera,camera),restore,
            Expression.Convert(restoreValue,restore.GetParameters()[0].ParameterType)),restoreCamera,restoreValue).Compile();
        var a=Expression.Parameter(typeof(object));var r=Expression.Parameter(typeof(object));
        var toRotation=rot.GetMethod("ToUeRotator",Type.EmptyTypes) ?? throw new MissingMethodException("ToUeRotator");
        var setter=actorType.GetMethod("K2_SetActorRotation",new[]{toRotation.ReturnType,typeof(bool)});
        if(setter?.ReturnType!=typeof(bool))return IntPtr.Zero;
        setRotation=Expression.Lambda<Action<object,object>>(Expression.Block(Expression.Call(Expression.Convert(a,actorType),setter,
            Expression.Call(Expression.Convert(r,rot),toRotation),Expression.Constant(false)),Expression.Empty()),a,r).Compile();
        var cam=Expression.Parameter(typeof(object));var instance=Expression.Convert(cam,camera);
        var model=Member(instance,"CameraModel");var mode=Member(model,"CameraMode");
        var modeType=Nullable.GetUnderlyingType(mode.Type) ?? mode.Type;
        if(!modeType.IsEnum || !Enum.IsDefined(modeType,"LockOn"))throw new InvalidOperationException("Camera mode metadata has no LockOn state.");
        var lockOn=Expression.Convert(Expression.Constant(Enum.Parse(modeType,"LockOn"),modeType),mode.Type);
        gameplay=Expression.Lambda<Func<object,bool>>(Expression.AndAlso(Expression.NotEqual(model,Expression.Constant(null,model.Type)),
            Expression.Equal(mode,lockOn)),cam).Compile();
        var modify=Member(instance,"CameraModifyController");var guide=Member(instance,"CameraGuideController");
        var nonGameplay=Expression.OrElse(Expression.OrElse(Expression.Equal(model,Expression.Constant(null,model.Type)),
            Expression.NotEqual(mode,lockOn)),Expression.AndAlso(Expression.NotEqual(guide,Expression.Constant(null,guide.Type)),
            Member(guide,"ForceUsingCameraGuideParameters")));
        // Gameplay distance/FOV/banking effects are not a framing takeover.
        // A character montage and its end condition do not identify a camera
        // animation: sprint buffs also carry them. Keep native roll untouched.
        var settings=Member(modify,"ModifySettings");
        Expression spatial=Member(modify,"ModifyArmRotationPitch");
        foreach(var name in new[]{"ModifyArmRotationYaw","ModifyArmOffset","ModifyCameraOffset","ModifyPlayerLocation"})
            spatial=Expression.OrElse(spatial,Member(modify,name));
        Expression scriptedSettings=Expression.AndAlso(Member(settings,"IsModifiedArmRotation"),
            Expression.OrElse(Member(settings,"IsModifiedArmRotationPitch"),Member(settings,"IsModifiedArmRotationYaw")));
        foreach(var name in new[]{"IsLockInput","IsLerpArmLocation","IsModifiedArmOffset","IsModifiedCameraOffset","IsUseArmLengthFloatCurve"})
            scriptedSettings=Expression.OrElse(scriptedSettings,Member(settings,name));
        spatial=Expression.OrElse(spatial,Expression.AndAlso(Expression.NotEqual(settings,Expression.Constant(null,settings.Type)),scriptedSettings));
        var fade=Member(modify,"ModifyFadeOutData");
        Expression fadeSpatial=Member(fade,"ModifyArmRotationPitch");
        foreach(var name in new[]{"ModifyArmRotationYaw","ModifyArmOffset","ModifyCameraOffset","ModifyPlayerLocation"})
            fadeSpatial=Expression.OrElse(fadeSpatial,Member(fade,name));
        var modifying=Expression.AndAlso(Expression.NotEqual(modify,Expression.Constant(null,modify.Type)),
            Expression.OrElse(Expression.AndAlso(Member(modify,"IsModified"),spatial),
                Expression.AndAlso(Member(modify,"IsModifyFadeOut"),
                    Expression.AndAlso(Expression.NotEqual(fade,Expression.Constant(null,fade.Type)),fadeSpatial))));
        var automatic=Expression.AndAlso(Expression.NotEqual(modify,Expression.Constant(null,modify.Type)),
            Expression.AndAlso(Expression.OrElse(Member(modify,"IsModified"),Member(modify,"IsModifyFadeOut")),Expression.Not(modifying)));
        automaticModifier=Expression.Lambda<Func<object,bool>>(automatic,cam).Compile();
        scripted=Expression.Lambda<Func<object,bool>>(Expression.OrElse(nonGameplay,modifying),cam).Compile();
        // Skill modifiers still use the gameplay camera. Apply tilt after their
        // native movement; only a camera-mode/guide takeover owns its own framing.
        tiltScripted=Expression.Lambda<Func<object,bool>>(nonGameplay,cam).Compile();
        var returning=Expression.AndAlso(Expression.NotEqual(modify,Expression.Constant(null,modify.Type)),
            Expression.AndAlso(Expression.Not(Member(modify,"IsModified")),Expression.AndAlso(Member(modify,"IsModifyFadeOut"),
                Expression.AndAlso(Expression.NotEqual(fade,Expression.Constant(null,fade.Type)),Member(fade,"ModifyZoomModifier")))));
        zoomReturn=Expression.Lambda<Func<object,object>>(Expression.Condition(returning,Expression.Convert(fade,typeof(object)),
            Expression.Constant(null,typeof(object))),cam).Compile();
        setReturnDistance=Write<float>(fade.Type,"FinalArmLength");
        var sequence=camera.Assembly.GetType("CSharpScript.Game.Camera.SequenceCameraPlayerComponent",true);
        var play=sequence.GetMethod("PlayCameraSequence");
        if(play==null || play.IsStatic || play.ReturnType!=typeof(bool))return IntPtr.Zero;
        var parameters=play.GetParameters();
        var expected=new[]{"SSequenceCamera_Settings","Boolean","FRotator","TsBaseCharacter","FName","FName","FVector","Single",
            "Boolean","Boolean","Boolean","Boolean","Boolean","Boolean","SSequenceCamera_SpecificConfig"};
        if(parameters.Length!=17 || parameters[15].ParameterType!=typeof(int?) || parameters[16].ParameterType!=typeof(long?))return IntPtr.Zero;
        for(int i=0;i<expected.Length;++i)if(parameters[i].ParameterType.Name!=expected[i] || parameters[i].ParameterType.IsByRef)return IntPtr.Zero;
        var seq=Expression.Parameter(typeof(object));var sequenceModel=Member(Expression.Convert(seq,sequence),"CameraModelInstanceInternal");
        var fight=Member(sequenceModel,"FightCamera");var logic=Member(fight,"LogicComponent");
        if(logic.Type!=camera)return IntPtr.Zero;
        sequenceFightCamera=Expression.Lambda<Func<object,object>>(Expression.Condition(
            Expression.AndAlso(Expression.NotEqual(sequenceModel,Expression.Constant(null,sequenceModel.Type)),Expression.NotEqual(fight,Expression.Constant(null,fight.Type))),
            Expression.Convert(logic,typeof(object)),Expression.Constant(null,typeof(object))),seq).Compile();
        var modifier=camera.Assembly.GetType("CameraModifyController",true);
        modifierCamera=Read<object>(modifier,"Camera");
        var apply=modifier.GetMethod("ApplyCameraModify");
        if(apply==null || apply.IsStatic || apply.ReturnType!=typeof(int))return IntPtr.Zero;
        var modifyParameters=apply.GetParameters();
        if(modifyParameters.Length!=12 || modifyParameters[6].ParameterType.Name!="UAnimSequenceBase" || modifyParameters[6].ParameterType.IsValueType)return IntPtr.Zero;
        var assembly=AssemblyBuilder.DefineDynamicAssembly(new AssemblyName("WuWaEnhancer.CameraUpdate"),AssemblyBuilderAccess.Run);
        var type=assembly.DefineDynamicModule("CameraUpdate").DefineType("WuWaEnhancerCameraUpdate",TypeAttributes.Public|TypeAttributes.Abstract|TypeAttributes.Sealed);
        targets[0]=camera;targets[1]=input;targets[2]=camera;
        var names=new[]{nameof(Transform),nameof(Input),nameof(Fov)};
        for(int i=0;i<3;++i){
            var method=type.DefineMethod(names[i],MethodAttributes.Public|MethodAttributes.Static,typeof(void),new[]{targets[i],typeof(float)});
            var il=method.GetILGenerator();il.Emit(OpCodes.Ldarg_0);il.Emit(OpCodes.Ldarg_1);il.Emit(OpCodes.Call,typeof(CameraBridge).GetMethod(names[i]));il.Emit(OpCodes.Ret);
            var pointer=type.DefineField("Original"+i,typeof(IntPtr),FieldAttributes.Public|FieldAttributes.Static);
            var forward=type.DefineMethod("Forward"+i,MethodAttributes.Public|MethodAttributes.Static,typeof(void),new[]{typeof(object),typeof(float)});
            il=forward.GetILGenerator();il.Emit(OpCodes.Ldarg_0);il.Emit(OpCodes.Castclass,targets[i]);il.Emit(OpCodes.Ldarg_1);
            il.Emit(OpCodes.Ldsfld,pointer);il.Emit(OpCodes.Conv_I);
            il.EmitCalli(OpCodes.Calli,CallingConventions.Standard,typeof(void),new[]{targets[i],typeof(float)},null);il.Emit(OpCodes.Ret);
        }
        GuardedEntry(type,play,3,typeof(CameraBridge).GetMethod(nameof(SuppressSequence)),new[]{0,16,17},0);
        GuardedEntry(type,apply,4,typeof(CameraBridge).GetMethod(nameof(SuppressModifier)),new[]{0,7},-1);
        var applyConfig=camera.GetMethod("ApplyConfig",Type.EmptyTypes);
        if(applyConfig==null || applyConfig.IsStatic || applyConfig.ReturnType!=typeof(void))return IntPtr.Zero;
        var configEntry=type.DefineMethod("Guard5",MethodAttributes.Public|MethodAttributes.Static,typeof(void),new[]{camera});
        var configPointer=type.DefineField("Original5",typeof(IntPtr),FieldAttributes.Public|FieldAttributes.Static);
        var configIl=configEntry.GetILGenerator();configIl.Emit(OpCodes.Ldarg_0);configIl.Emit(OpCodes.Ldsfld,configPointer);configIl.Emit(OpCodes.Conv_I);
        configIl.EmitCalli(OpCodes.Calli,CallingConventions.Standard,typeof(void),new[]{camera},null);
        configIl.Emit(OpCodes.Ldarg_0);configIl.Emit(OpCodes.Call,typeof(CameraBridge).GetMethod(nameof(UpdateLimits)));configIl.Emit(OpCodes.Ret);
        var wrapper=type.CreateTypeInfo().AsType();
        for(int i=0;i<3;++i) {
            entries[i]=wrapper.GetMethod(names[i]).MethodHandle.GetFunctionPointer();
            originalPointers[i]=wrapper.GetField("Original"+i);
            originals[i]=(Action<object,float>)wrapper.GetMethod("Forward"+i).CreateDelegate(typeof(Action<object,float>));
        }
        for(int i=3;i<6;++i){entries[i]=wrapper.GetMethod("Guard"+i).MethodHandle.GetFunctionPointer();originalPointers[i]=wrapper.GetField("Original"+i);}
        return entries[0];
    }
    public static IntPtr GetEntry(int index) => entries[index];
    public static void SetOriginal(int index,IntPtr address) {originalPointers[index].SetValue(null,address);}
}
}
