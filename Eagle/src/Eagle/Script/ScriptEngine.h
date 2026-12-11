#pragma once

#include "ScriptUtils.h"

#include "Eagle/Core/Timestep.h"
#include "Eagle/Core/GUID.h"
#include "Eagle/AI/BehaviorGraph.h"

namespace Eagle
{
	class Entity;
	struct CollisionInfo;

	namespace AIPerception
	{
		struct Stimulus;
	}

	struct EntityInstance
	{
		EntityScriptMethods Methods;
		Scope<MonoInstance> Instance;
		bool bDestroyed = false; // `OnDestroy` is called once per instance, no matter how many times it's requested

		MonoObject* GetMonoInstance() const { return Instance ? Instance->GetInstance() : nullptr; }
	};

	class ScriptEngine
	{
	public:
		static void Init(const Path& assemblyPath);
		static void Shutdown();

		static MonoImage* GetCoreAssemblyImage();

		static MonoClass* GetEntityClass();
		static MonoClass* GetAssetClass();
		static MonoClass* GetVector3Class();
		static MonoMethod* GetMethod(MonoImage* image, const std::string& methodDesc);
		static UnmanagedMethod GetMethodUnmanaged(MonoImage* image, const ScriptClass& classData, const std::string& methodDesc, bool bCheckParents = false);
		static MonoObject* Construct(const std::string& fullName, bool callConstructor, void** parameters);
		static MonoObject* CallMethod(MonoObject* object, MonoMethod* method, void** params = nullptr);
		static std::string GetStringProperty(const std::string& propertyName, MonoClass* classType, MonoObject* object);

		static void Reset();

		static void UpdateDebuggerInfo();
		static void WaitForDebugger();

		static bool InstantiateEntityClass(Entity entity);
		static bool CopyFieldsToRuntime(Entity entity);
		static EntityInstance* CreateEntityInstance(const Entity& entity);
		static EntityInstance* GetEntityInstance(const Entity& entity);
		static MonoObject* GetEntityMonoObject(Entity entity);
		static MonoObject* GetEntityMonoObject(GUID entityID);

		[[nodiscard]] static uint32_t Instantiate(MonoClass* klass, std::string_view debugName);
		[[nodiscard]] static uint32_t CreateHandle(MonoObject* object);
		static void FreeHandle(uint32_t handle);
		// Note: Don't cache this pointer. It might become invalid if Garbage Collector decides to move it around
		static MonoObject* GetHandleInstance(uint32_t handle);

		static void OnCreateEntity(const Entity& entity);
		static void OnUpdateEntity(const Entity& entity, Timestep ts);
		static void OnLateUpdateEntity(const Entity& entity, Timestep ts);
		static void OnEventEntity(const Entity& entity, void* eventObj);
		static void OnEventEntity(const Entity& entity, Event& e);
		static void OnAnimationEventEntity(const Entity& entity, const std::string& eventName, float time);
		static void OnSequenceEventEntity(const Entity& entity, const std::string& eventName, float time);
		static void OnPhysicsUpdateEntity(const Entity& entity, Timestep ts);
		static void OnDestroyEntity(const Entity& entity);

		static void OnCollisionBegin(const Entity& entity, const Entity& other, const CollisionInfo& collisionInfo);
		static void OnCollisionEnd(const Entity& entity, const Entity& other, const CollisionInfo& collisionInfo);
		static void OnTriggerBegin(const Entity& entity, const Entity& other);
		static void OnTriggerEnd(const Entity& entity, const Entity& other);

		static void OnPerceptionUpdated(const Entity& entity, const Entity& target, const AIPerception::Stimulus& stimulus);
		static void OnPerceptionForgotten(const Entity& entity, const Entity& target);

		static bool HasUIMouseEvent(const Entity& entity, UIMouseEvent event);
		static void OnUIMouseEvent(const Entity& entity, UIMouseEvent event, Mouse button = Mouse::ButtonLeft);

		// @bRemoveScriptIfInvalid. If the module is empty/invalid, also removes the entity's script instance.
		// Pass false for entities that can't have an instance yet (e.g. while deserializing), so the global instance map isn't touched.
		// Then it's safe to call on a background thread
		static void UpdateEntityPublicFields(Entity entity, bool bRemoveScriptIfInvalid = true);
		static void RemoveEntityScript(const Entity& entity);
		static bool ModuleExists(const std::string& moduleName);
		static bool IsEntityModuleValid(const Entity& entity);

		static bool LoadAppAssembly(const Path& path);
		static bool IsValidAppAssembly();
		static void ParsePublicFields(MonoClass* klass, MonoObject* instance, std::vector<PublicField>& publicFields);

		static const std::map<std::string, EntityScriptClass>& GetEntityClasses() { return s_EntityClasses; }
		static const AIBehaviorClasses& GetCoreAIClasses() { return s_CoreAIClasses; }
		static const AIBehaviorClasses& GetUserAIClasses() { return s_UserAIClasses; }
		static AIBehaviorClassData GetAIClassData(const std::string& fullName);

		[[nodiscard]] static GUID AddOnAppAssemblyReloadedCallback(const std::function<void()>& callback)
		{
			GUID id{};
			std::scoped_lock lock(s_Mutex);
			s_AppAssemblyReloadedCallbacks[id] = callback;
			return id;
		}

		static void AddOnAppAssemblyReloadedCallback(const GUID& id, const std::function<void()>& callback)
		{
			std::scoped_lock lock(s_Mutex);
			s_AppAssemblyReloadedCallbacks[id] = callback;
		}

		static void RemoveOnAppAssemblyReloadedCallback(GUID id)
		{
			std::scoped_lock lock(s_Mutex);
			s_AppAssemblyReloadedCallbacks.erase(id);
		}

		// Returns AITaskManager
		static Scope<MonoInstance> InstantiateBehaviorGraph(const AIBehaviorNode& root);
		static void UpdateAIBehaviorNodePublicFields(AIBehaviorNode& node);
		static void UpdateAIClassPublicFields(AIBehaviorClassData& classData);

		static size_t GetMonoArrayLength(MonoObject* instance, MonoClassField* field);
		static size_t GetMonoArrayLength(MonoObject* instance, MonoProperty* property);

		static void HandleException(MonoObject* exception);

	private:
		static bool LoadCoreAssembly(const Path& assemblyPath);
		static MonoAssembly* LoadAssembly(const Path& assemblyPath);
		static MonoAssembly* LoadAssemblyFromFile(const Path& assemblyPath);
		static MonoImage* GetAssemblyImage(MonoAssembly* assembly);

		static MonoClass* GetAIMonoClass(const AIBehaviorClassData& classData);
		static void InstantiateAINode(const AIBehaviorNode& node, Scope<MonoInstance>* outRootInstance, MonoObject* parentInstance = nullptr);
		static void AddDecorators(const AIBehaviorNode& node, MonoObject* instance);

		static bool CopyFieldsToRuntime_Internal(Entity entity, const EntityInstance* entityInstance);
		static bool InitEntityScript(Entity entity);
		static MonoObject* InstantiateEntityUnmanaged(GUID entityID); // Can be GarbageCollected. ScriptEngine just creates it and forgets aboit it

		static void LoadListOfAppAssemblyClasses();
		static void LoadListOfCoreAIClasses();
		static std::vector<PublicField> LoadClassPublicFields(MonoClass* monoClass, std::string_view debugName);
		static void TryToRestoreOldValues(std::vector<PublicField>& publicFields, const std::vector<PublicField>& oldValues);

	private:
		static std::mutex s_Mutex;

		static std::map<std::string, EntityScriptClass> s_EntityClasses; // FullName -> Data
		static ankerl::unordered_dense::map<GUID, EntityInstance> s_EntityInstanceDataMap;

		static AIBehaviorClasses s_CoreAIClasses;
		static AIBehaviorClasses s_UserAIClasses;

		static ankerl::unordered_dense::map<GUID, std::function<void()>> s_AppAssemblyReloadedCallbacks;
	};
}