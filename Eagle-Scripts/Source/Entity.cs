using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Reflection;
using System.Runtime.CompilerServices;

namespace Eagle
{
    public struct CollisionInfo
    {
        public Vector3 Position;
        public Vector3 Normal;
        public Vector3 Impulse;
        public Vector3 Force;
    }

    // How the physics of an entity reacts to transform changes
    public enum PhysicsMove
    {
        // A kinematic body reaches the new transform during the next physics update and pushes what's in its way.
        // A dynamic body is driven by the simulation, so it's teleported, keeping its velocity (to move it, set its velocity).
        // A ragdoll stays where it is
        Move,
        Teleport, // Teleported, keeping the velocity. A ragdoll is teleported along
        Reset     // Teleported, and the velocity is reset. A ragdoll is teleported along and stops
    }

	// What a transform (entity) inherits from its parent
    public enum TransformInheritFlag
    {
        None = 0,
        Location = 1 << 0,
        // If it's not inherited, the relative rotation is the world rotation, and the relative location is along the world's axes
        Rotation = 1 << 1,
        // If it's not inherited, the relative scale is the world scale, and the relative location isn't scaled
        Scale = 1 << 2,
        All = Location | Rotation | Scale
    }

    internal enum ComponentKind
    {
        Engine,  // Declared in Eagle-Scripts, C++ backed, registered in ScriptEngineRegistry
        User,    // Pure C#, stored per-entity by the engine but never exposed to the editor/serializer
        Invalid, // Not a component, or a user type that inherits an engine component (SceneComponent, CameraComponent, ...)
    }

    // Whether an entity is updated while the game runs, depending on whether the scene is paused (see `Scene.Paused`).
    // Note: the physics and the nav mesh crowd are simulated for the whole scene, meaning they stop while the scene is paused, and they use its time scale
    public enum ProcessMode
    {
        Inherit,    // The same as its parent's. An entity without a parent is `Pausable`
        Pausable,   // Updated while the scene isn't paused
        WhenPaused, // Updated only while the scene is paused (for example, a pause menu)
        Always,     // Always updated
        Disabled,   // Never updated
    }

    // Whether `Scene.TimeScale` affects an entity's time step
    public enum SceneTimeScaleMode
    {
        Inherit, // The same as its parent's. An entity without a parent applies it
        Apply,
        Ignore,  // For example, a pause menu that run at the same speed in slow motion
    }

    internal static class ComponentTypeInfo
    {
        private static readonly Assembly s_CoreAssembly = typeof(Component).Assembly;
        private static readonly Dictionary<Type, ComponentKind> s_Cache = new Dictionary<Type, ComponentKind>();

        public static ComponentKind GetKind(Type type)
        {
            if (type == null)
                return ComponentKind.Invalid;

            if (!s_Cache.TryGetValue(type, out ComponentKind kind))
            {
                kind = Classify(type);
                s_Cache[type] = kind;
            }
            return kind;
        }

        public static void LogInvalid(Type type, string functionName)
        {
            string reason;
            if (type == null)
                reason = "Type is null";
            else if (!typeof(Component).IsAssignableFrom(type))
                reason = $"'{type.FullName}' is not a component";
            else
                reason = $"User component '{type.FullName}' must derive from 'Eagle.Component' directly or from another user component. " +
                         $"It inherits engine component '{GetFirstEngineBase(type)?.FullName}'";

            Log.Error($"Failed to call '{functionName}'. {reason}");
        }

        private static ComponentKind Classify(Type type)
        {
            if (!typeof(Component).IsAssignableFrom(type))
                return ComponentKind.Invalid;

            if (type.Assembly == s_CoreAssembly)
                return ComponentKind.Engine;

            // A user component must not inherit engine behaviour (SceneComponent, LightComponent, CameraComponent, ...):
            // those wrappers forward everything to C++ data that doesn't exist for user types.
            return GetFirstEngineBase(type) == typeof(Component) ? ComponentKind.User : ComponentKind.Invalid;
        }

        // Walks up the inheritance chain skipping user classes, returns the first class declared in Eagle-Scripts
        private static Type GetFirstEngineBase(Type type)
        {
            Type engineBase = type.BaseType;
            while (engineBase != null && engineBase.Assembly != s_CoreAssembly)
                engineBase = engineBase.BaseType;
            return engineBase;
        }
    }

    internal static class ComponentTypeInfo<T> where T : Component
    {
        public static readonly ComponentKind Kind = ComponentTypeInfo.GetKind(typeof(T));
    }

    public class Entity
    {
        // First `Entity` is an entity that owns a callback
        private Action<Entity, Entity, CollisionInfo> m_CollisionBeginCallbacks;
        private Action<Entity, Entity, CollisionInfo> m_CollisionEndCallbacks;
        private Action<Entity, Entity> m_TriggerBeginCallbacks;
        private Action<Entity, Entity> m_TriggerEndCallbacks;
        // Entity - entity that took damage;
        // Entity - damage source;
        // float - the damage it actually took
        protected Action<Entity, Entity, float> m_OnTookDamageCallbacks;

        public GUID ID { get; private set; }

        protected Entity() {  }

        internal Entity(GUID id) { ID = id; }

        public virtual void OnCreate() { }

        public virtual void OnDestroy() { }

        // @ts. The time step of the entity (ts = frameTs * EffectiveTimeScale)
        public virtual void OnUpdate(float ts) { }

        // Called after `OnUpdate` of every entity, and after the ragdolls and the entities attached to bones are updated.
        // @ts. The time step of the entity (ts = frameTs * EffectiveTimeScale)
        public virtual void OnLateUpdate(float ts) { }

        public virtual void OnPhysicsUpdate(float ts) { }

        public virtual void OnEvent(Event e) { }

        public virtual void OnAnimationEvent(string eventName, float time) { }

        // Called when a scene sequence played by this entity's Scene Sequence component passes an event key.
        // @time. Time of the key inside the sequence
        public virtual void OnSequenceEvent(string eventName, float time) { }

        // 2D UI mouse events. Called before `OnUpdate`. The mouse hits hit-testable images & texts (see `bHitTestable` of Text2DComponent & Image2DComponent).
        public virtual void OnMouseEnter() { }
        public virtual void OnMouseExit() { }
        public virtual void OnMouseDown(MouseButton button) { }
        public virtual void OnMouseUp(MouseButton button) { } // Note: `Up` is called for the entity that got `Down`, even if the mouse has left it
        public virtual void OnMouseClick(MouseButton button) { } // Pressed and released over this entity

        // Called when a target is sensed (seen, heard, or it damaged this entity), or it's lost from sight (`stimulus.bSensed` is false).
        // `target` can be null if it was reported without an instigator
        // Note: Called before `OnUpdate`.
        public virtual void OnPerceptionUpdated(Entity target, AIStimulus stimulus) { }

        // Called when the target is forgotten by every sense. `target` is null for the unknown source
        // Note: Called before `OnUpdate`.
        public virtual void OnPerceptionForgotten(Entity target) { }

        // C++ calls the callbacks above through these, so that the debugger stops on exceptions that scripts don't handle and shows the whole call stack
        [DebuggerHidden] internal void Invoke_OnCreate() { try { OnCreate(); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnDestroy() { try { OnDestroy(); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnUpdate(float ts) { try { OnUpdate(ts); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnLateUpdate(float ts) { try { OnLateUpdate(ts); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnPhysicsUpdate(float ts) { try { OnPhysicsUpdate(ts); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnEvent(Event e) { try { OnEvent(e); } catch (Exception ex) when (RuntimeException.BreakOnUnhandled(ex)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnAnimationEvent(string eventName, float time) { try { OnAnimationEvent(eventName, time); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnSequenceEvent(string eventName, float time) { try { OnSequenceEvent(eventName, time); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnMouseEnter() { try { OnMouseEnter(); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnMouseExit() { try { OnMouseExit(); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnMouseDown(MouseButton button) { try { OnMouseDown(button); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnMouseUp(MouseButton button) { try { OnMouseUp(button); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }
        [DebuggerHidden] internal void Invoke_OnMouseClick(MouseButton button) { try { OnMouseClick(button); } catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; } }

        // Returns actual damage that was taken. If this entity has `AIPerceptionComponent`, it senses `source`
        public virtual float TakeDamage(Entity source, float damage)
        {
            AIPerception.ReportDamage(this, source, damage);
            if (m_OnTookDamageCallbacks != null)
                m_OnTookDamageCallbacks.Invoke(this, source, damage);
            return damage;
        }

        public Entity GetParent() { return GetParent_Native(ID); }

        // Sets the parent and the bone of its skeletal mesh to follow. A null parent detaches it.
        // Note: it keeps the world transform and the inherit flags
        public void SetParent(Entity parent, string boneName = "")
        {
            SetParent_Native(ID, parent != null ? parent.ID : GUID.Null(), boneName ?? "");
        }

        // Attaches the entity to a bone of its parent's skeletal mesh (it follows the bone instead of the parent)
        public void SetParentBone(string boneName)
        {
            SetParentBone_Native(ID, boneName ?? "");
        }

        public string GetParentBone()
        {
            return GetParentBone_Native(ID);
        }

        // What it inherits from its parent, or from the bone it's attached to.
        // Note: it keeps the world transform
        public void SetInheritFlags(TransformInheritFlag flags)
        {
            SetInheritFlags_Native(ID, flags);
        }

        public TransformInheritFlag GetInheritFlags()
        {
            return GetInheritFlags_Native(ID);
        }

        public Entity[] Children
        {
            get => GetChildren_Native(ID);
        }

        public Transform GetWorldTransform()
        {
            GetWorldTransform_Native(ID, out Transform result);
            return result;
        }

        public void SetWorldTransform(Transform transform, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetWorldTransform_Native(ID, ref transform, physicsMove);
        }

        public Vector3 GetWorldLocation()
        {
            GetWorldLocation_Native(ID, out Vector3 result);
            return result;
        }

        public void SetWorldLocation(Vector3 location, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetWorldLocation_Native(ID, ref location, physicsMove);
        }

        public Rotator GetWorldRotation()
        {
            GetWorldRotation_Native(ID, out Rotator result);
            return result;
        }

        public void SetWorldRotation(Rotator rotation, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetWorldRotation_Native(ID, ref rotation, physicsMove);
        }

        public Vector3 GetWorldScale()
        {
            GetWorldScale_Native(ID, out Vector3 result);
            return result;
        }

        public void SetWorldScale(Vector3 scale, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetWorldScale_Native(ID, ref scale, physicsMove);
        }

        // Relative to the parent. Without a parent, it's the world transform
        public Transform GetRelativeTransform()
        {
            GetRelativeTransform_Native(ID, out Transform result);
            return result;
        }

        public void SetRelativeTransform(Transform transform, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetRelativeTransform_Native(ID, ref transform, physicsMove);
        }

        public Vector3 GetRelativeLocation()
        {
            GetRelativeLocation_Native(ID, out Vector3 result);
            return result;
        }

        public void SetRelativeLocation(Vector3 location, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetRelativeLocation_Native(ID, ref location, physicsMove);
        }

        public Rotator GetRelativeRotation()
        {
            GetRelativeRotation_Native(ID, out Rotator result);
            return result;
        }

        public void SetRelativeRotation(Rotator rotation, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetRelativeRotation_Native(ID, ref rotation, physicsMove);
        }

        public Vector3 GetRelativeScale()
        {
            GetRelativeScale_Native(ID, out Vector3 result);
            return result;
        }

        public void SetRelativeScale(Vector3 scale, PhysicsMove physicsMove = PhysicsMove.Teleport)
        {
            SetRelativeScale_Native(ID, ref scale, physicsMove);
        }

        public string Tag
        {
            get
            {
                return GetTag_Native(ID);
            }
            set
            {
                SetTag_Native(ID, value);
            }
        }

        public ProcessMode ProcessMode
        {
            get => GetProcessMode_Native(ID);
            set => SetProcessMode_Native(ID, value);
        }

        // Whether `Scene.TimeScale` applies to it
        public SceneTimeScaleMode SceneTimeScale
        {
            get => GetSceneTimeScaleMode_Native(ID);
            set => SetSceneTimeScaleMode_Native(ID, value);
        }

        // Multiplies the time step of the entity and its children (they multiply theirs by it too, unless they don't inherit it).
        // 0 - it's frozen. It can't be negative.
        // Note: it doesn't apply to the physics and the nav mesh crowd, they use `Scene.TimeScale`
        public float TimeScale
        {
            get => GetTimeScale_Native(ID);
            set => SetTimeScale_Native(ID, value);
        }

        // If false, its `TimeScale` isn't affected by its parent's. For example, an effect that runs at its own speed while its parent is slowed or frozen.
        // Note: it doesn't change whether `Scene.TimeScale` applies (see `SceneTimeScale`)
        public bool InheritTimeScale
        {
            get => GetInheritTimeScale_Native(ID);
            set => SetInheritTimeScale_Native(ID, value);
        }

        // True if it's updated now
        public bool IsProcessing => IsProcessing_Native(ID);

        // What its time step is multiplied by (its own `TimeScale`, its parents, and the scene's `Scene.TimeScale`).
        // See `TimeScale`, `SceneTimeScale`, `InheritTimeScale`, and `Scene.TimeScale`
        public float EffectiveTimeScale => GetEffectiveTimeScale_Native(ID);

        public T AddComponent<T>() where T : Component, new()
        {
            ComponentKind kind = ComponentTypeInfo<T>.Kind;
            if (kind == ComponentKind.Invalid)
            {
                ComponentTypeInfo.LogInvalid(typeof(T), nameof(AddComponent));
                return null;
            }

            if (kind == ComponentKind.User)
            {
                // Same semantics as engine components: adding twice is an error and you get the existing one back.
                if (HasUserComponent_Native(ID, typeof(T)))
                {
                    Log.Error($"Couldn't add component '{typeof(T).Name}' to '{GetName()}'. This component already exists!");
                    return GetUserComponent_Native(ID, typeof(T)) as T;
                }

                T userComponent = new T();
                userComponent.Parent = this;
                return AddUserComponent_Native(ID, userComponent) ? userComponent : null;
            }

            AddComponent_Native(ID, typeof(T));
            T component = new T();
            component.Parent = this;
            return component;
        }

        public void RemoveComponent<T>() where T : Component, new()
        {
            switch (ComponentTypeInfo<T>.Kind)
            {
                case ComponentKind.User:   RemoveUserComponent_Native(ID, typeof(T)); break;
                case ComponentKind.Engine: RemoveComponent_Native(ID, typeof(T)); break;
                default: ComponentTypeInfo.LogInvalid(typeof(T), nameof(RemoveComponent)); break;
            }
        }

        public bool HasComponent<T>() where T : Component, new()
        {
            return HasComponent(ComponentTypeInfo<T>.Kind, typeof(T));
        }

        public bool HasComponent(Type type)
        {
            return HasComponent(ComponentTypeInfo.GetKind(type), type);
        }

        private bool HasComponent(ComponentKind kind, Type type)
        {
            switch (kind)
            {
                case ComponentKind.User:   return HasUserComponent_Native(ID, type);
                case ComponentKind.Engine: return HasComponent_Native(ID, type);
                default:
                    ComponentTypeInfo.LogInvalid(type, nameof(HasComponent));
                    return false;
            }
        }

        public T GetComponent<T>() where T : Component, new()
        {
            ComponentKind kind = ComponentTypeInfo<T>.Kind;
            if (kind == ComponentKind.Invalid)
            {
                ComponentTypeInfo.LogInvalid(typeof(T), nameof(GetComponent));
                return null;
            }

            if (kind == ComponentKind.User)
                return GetUserComponent_Native(ID, typeof(T)) as T;

            if (HasComponent_Native(ID, typeof(T)))
            {
                T component = new T();
                component.Parent = this;
                return component;
            }
            return null;
        }

        public bool IsValid() { return IsValid_Native(ID); }

        // True if the entity will be destroyed at the beginning of the next frame
        public bool IsPendingDestroy() { return IsPendingDestroy_Native(ID); }

        public Vector3 GetForwardVector()
        {
            GetForwardVector_Native(ID, out Vector3 result);
            return result;
        }
        
        public Vector3 GetRightVector()
        {
            GetRightVector_Native(ID, out Vector3 result);
            return result;
        }

        public Vector3 GetUpVector()
        {
            GetUpVector_Native(ID, out Vector3 result);
            return result;
        }

        // This does nothing if `IsPendingDestroy` is true
        public void Destroy(bool bDestroyChildren = false)
        {
            DestroyEntity_Native(ID, bDestroyChildren);
        }

        // Outlines everything this entity renders (static/skeletal meshes, sprites, 3D texts, billboards)
        // Note: child entities aren't affected.
        public void SetOutline(OutlineSettings settings)
        {
            SetOutline_Native(ID, ref settings.Color, settings.Mode, settings.Thickness, settings.HiddenOpacity);
        }

        public void SetOutline(Color4 color, OutlineMode mode = OutlineMode.DimHidden, float thickness = 2f)
        {
            SetOutline(new OutlineSettings(color, mode, thickness));
        }

        public void RemoveOutline() { RemoveOutline_Native(ID); }

        public bool HasOutline() { return HasOutline_Native(ID); }

        // Returns false if the entity doesn't have an outline
        public bool GetOutline(out OutlineSettings settings)
        {
            settings = new OutlineSettings();
            return GetOutline_Native(ID, out settings.Color, out settings.Mode, out settings.Thickness, out settings.HiddenOpacity);
        }

        // It uses readback from the GPU, so the answer is a few frames late.
        // It's not recommended for entity picking/selection, because, again, it's a few frames late.
        // And if a mouse hovers a new entity this frame, it won't be detected as hovered, instead the previous entity would be.
        // Although, that's fine for hover effects.
        // If you need more precise picking/selection, use `EntityPicker` class
        public bool IsMouseHovered() { return IsMouseHovered_Native(ID); }

        // @mouseCoord. Mouse coord within a viewport. It's a few frames late (see the comment above `IsMouseHovered()`)
        public bool IsMouseHovered(Vector2 mouseCoord) { return IsMouseHoveredByCoord_Native(ID, ref mouseCoord); }

        public void AddCollisionBeginCallback(Action<Entity, Entity, CollisionInfo> callback)
        {
            m_CollisionBeginCallbacks += callback;
        }

        public void RemoveCollisionBeginCallback(Action<Entity, Entity, CollisionInfo> callback)
        {
            m_CollisionBeginCallbacks -= callback;
        }

        public void AddCollisionEndCallback(Action<Entity, Entity, CollisionInfo> callback)
        {
            m_CollisionEndCallbacks += callback;
        }

        public void RemoveCollisionEndCallback(Action<Entity, Entity, CollisionInfo> callback)
        {
            m_CollisionEndCallbacks -= callback;
        }

        public void AddTriggerBeginCallback(Action<Entity, Entity> callback)
        {
            m_TriggerBeginCallbacks += callback;
        }

        public void RemoveTriggerBeginCallback(Action<Entity, Entity> callback)
        {
            m_TriggerBeginCallbacks -= callback;
        }

        public void AddTriggerEndCallback(Action<Entity, Entity> callback)
        {
            m_TriggerEndCallbacks += callback;
        }

        public void RemoveTriggerEndCallback(Action<Entity, Entity> callback)
        {
            m_TriggerEndCallbacks -= callback;
        }

        public void AddOnTookDamageCallback(Action<Entity, Entity, float> callback)
        {
            m_OnTookDamageCallbacks += callback;
        }

        public void RemoveOnTookDamageCallback(Action<Entity,   Entity, float> callback)
        {
            m_OnTookDamageCallbacks -= callback;
        }

        private void OnCollisionBegin(Entity otherEntity, Vector3 position, Vector3 normal, Vector3 impulse, Vector3 force)
        {
            if (m_CollisionBeginCallbacks != null)
            {
                CollisionInfo collisionInfo = new CollisionInfo();
                collisionInfo.Position = position;
                collisionInfo.Normal = normal;
                collisionInfo.Impulse = impulse;
                collisionInfo.Force = force;
                try { m_CollisionBeginCallbacks.Invoke(this, otherEntity, collisionInfo); }
                catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
            }
        }

        private void OnCollisionEnd(Entity otherEntity, Vector3 position, Vector3 normal, Vector3 impulse, Vector3 force)
        {
            if (m_CollisionEndCallbacks != null)
            {
                CollisionInfo collisionInfo = new CollisionInfo();
                collisionInfo.Position = position;
                collisionInfo.Normal = normal;
                collisionInfo.Impulse = impulse;
                collisionInfo.Force = force;
                try { m_CollisionEndCallbacks.Invoke(this, otherEntity, collisionInfo); }
                catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
            }
        }

        private void OnPerceptionUpdated_Internal(Entity target, AISense sense, bool bSensed, Vector3 location, float strength)
        {
            AIStimulus stimulus = new AIStimulus();
            stimulus.Sense = sense;
            stimulus.bSensed = bSensed;
            stimulus.Location = location;
            stimulus.Strength = strength;
            try { OnPerceptionUpdated(target, stimulus); }
            catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
        }

        private void OnPerceptionForgotten_Internal(Entity target)
        {
            try { OnPerceptionForgotten(target); }
            catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
        }

        private void OnTriggerBegin(Entity otherEntity)
        {
            if (m_TriggerBeginCallbacks != null)
            {
                try { m_TriggerBeginCallbacks.Invoke(this, otherEntity); }
                catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
            }
        }

        private void OnTriggerEnd(Entity otherEntity)
        {
            if (m_TriggerEndCallbacks != null)
            {
                try { m_TriggerEndCallbacks.Invoke(this, otherEntity); }
                catch (Exception e) when (RuntimeException.BreakOnUnhandled(e)) { throw; }
            }
        }

        public string GetName()
        {
            return GetEntityName_Native(ID);
        }

        public override string ToString()
        {
            return GetName();
        }

        public Entity GetChildrenByName(string name)
        {
            return GetChildrenByName_Native(ID, name);
        }

        public override bool Equals(object obj) => obj is Entity other && ID == other.ID;

        public static bool operator ==(Entity obj1, Entity obj2)
        {
            if (ReferenceEquals(obj1, null))
            {
                return ReferenceEquals(obj2, null);
            }
            return obj1.Equals(obj2); // Delegate to Equals method
        }

        public static bool operator !=(Entity left, Entity right) => !(left == right);

        public override int GetHashCode() => ID.GetHashCode();

        // C++ Method Implementations
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern Entity GetParent_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetParent_Native(in GUID entityID, GUID parentID, string boneName);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetParentBone_Native(in GUID entityID, string boneName);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern string GetParentBone_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetInheritFlags_Native(in GUID entityID, TransformInheritFlag flags);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern TransformInheritFlag GetInheritFlags_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern Entity[] GetChildren_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void AddComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void RemoveComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool HasComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool AddUserComponent_Native(in GUID entityID, Component component);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void RemoveUserComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool HasUserComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern Component GetUserComponent_Native(in GUID entityID, Type type);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool IsValid_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool IsPendingDestroy_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void DestroyEntity_Native(in GUID entityID, bool bDestroyChildren);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern string GetEntityName_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetForwardVector_Native(in GUID entityID, out Vector3 result);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetRightVector_Native(in GUID entityID, out Vector3 result);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetUpVector_Native(in GUID entityID, out Vector3 result);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern Entity GetChildrenByName_Native(in GUID entityID, string name);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetOutline_Native(in GUID entityID, ref Color4 color, OutlineMode mode, float thickness, float hiddenOpacity);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void RemoveOutline_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool HasOutline_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool GetOutline_Native(in GUID entityID, out Color4 color, out OutlineMode mode, out float thickness, out float hiddenOpacity);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool IsMouseHovered_Native(GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool IsMouseHoveredByCoord_Native(GUID entityID, ref Vector2 mouseCoord);

        //---World functions---
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetWorldTransform_Native(in GUID entityID, out Transform outTransform);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetWorldTransform_Native(in GUID entityID, ref Transform inTransform, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetWorldLocation_Native(in GUID entityID, out Vector3 outLocation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetWorldLocation_Native(in GUID entityID, ref Vector3 inLocation, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetWorldRotation_Native(in GUID entityID, out Rotator outRotation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetWorldRotation_Native(in GUID entityID, ref Rotator inRotation, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetWorldScale_Native(in GUID entityID, out Vector3 outScale);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetWorldScale_Native(in GUID entityID, ref Vector3 inScale, PhysicsMove physicsMove);

        //---Relative functions---
        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetRelativeTransform_Native(in GUID entityID, out Transform outTransform);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetRelativeTransform_Native(in GUID entityID, ref Transform inTransform, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetRelativeLocation_Native(in GUID entityID, out Vector3 outLocation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetRelativeLocation_Native(in GUID entityID, ref Vector3 inLocation, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetRelativeRotation_Native(in GUID entityID, out Rotator outRotation);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetRelativeRotation_Native(in GUID entityID, ref Rotator inRotation, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void GetRelativeScale_Native(in GUID entityID, out Vector3 outScale);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetRelativeScale_Native(in GUID entityID, ref Vector3 inScale, PhysicsMove physicsMove);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetTag_Native(in GUID entityID, string tag);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern string GetTag_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetProcessMode_Native(in GUID entityID, ProcessMode mode);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern ProcessMode GetProcessMode_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetTimeScale_Native(in GUID entityID, float timeScale);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern float GetTimeScale_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetSceneTimeScaleMode_Native(in GUID entityID, SceneTimeScaleMode mode);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern SceneTimeScaleMode GetSceneTimeScaleMode_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern void SetInheritTimeScale_Native(in GUID entityID, bool bInherit);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool GetInheritTimeScale_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern bool IsProcessing_Native(in GUID entityID);

        [MethodImpl(MethodImplOptions.InternalCall)]
        internal static extern float GetEffectiveTimeScale_Native(in GUID entityID);
    }
}
