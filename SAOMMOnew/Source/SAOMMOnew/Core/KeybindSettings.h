// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class UInputAction;
class UInputMappingContext;

/**
 *  Player-rebindable keyboard bindings (backlog row 47 / ADR-019).
 *
 *  Single source of truth for the defaults *and* the persisted user
 *  overrides of every action that the settings menu can rebind. The
 *  mapping contexts this project builds in code (the fallback IMC and the
 *  runtime sprint IMC) read their keys from here instead of hardcoding
 *  them, so a changed binding survives a restart and is picked up the next
 *  time a context is built.
 *
 *  Persistence follows the RayTracingSettings pattern: GConfig into the
 *  user layer of GEngineIni (never the repo standard in Config/).
 *
 *  Deliberately not using UEnhancedInputUserSettings / player-mappable key
 *  profiles: those need the mapping contexts to carry mappable-key settings
 *  and a key profile, while this project's live path builds its contexts in
 *  C++ (ADR-019 §G).
 */
namespace SAOMMOKeybinds
{
	/** One rebindable row: stable id (config key + code lookup), menu label, default. */
	struct FBinding
	{
		FName Id;
		FText Label;
		FKey Default;
	};

	/** Result of SetKey - the UI turns these into status lines. */
	enum class ESetKeyResult
	{
		/** Key stored and persisted. */
		Ok,
		/** Unknown binding id. */
		UnknownBinding,
		/** Key cannot be bound at all (invalid, or reserved for pause/creator). */
		InvalidKey,
		/**
		 *  Inventory collision: the inventory key is routed through
		 *  PlayerController::InputKey and detected via key state on the shared
		 *  IA_Interact, so it has to be unique - any duplicate would fire two
		 *  actions from one press.
		 */
		InventoryConflict,
	};

	/** Registry of every rebindable action, in menu order. */
	const TArray<FBinding>& GetRegistry();

	/** Current key for Id (persisted override, else the default). Invalid id -> EKeys::Invalid. */
	FKey GetKey(FName Id);

	/** Default key for Id (ignores persistence). Invalid id -> EKeys::Invalid. */
	FKey GetDefaultKey(FName Id);

	/**
	 *  Writes the current key of Id onto the Occurrence-th mapping of Action
	 *  inside Context (Occurrence separates e.g. the interact key from the
	 *  inventory key, which share IA_Interact). No-op when Context/Action is
	 *  null or the action is not mapped that often.
	 *
	 *  Mutates the context in place: the Enhanced Input rebuild re-reads the
	 *  mappings live, so the change is visible after
	 *  RequestRebuildControlMappings(). Never hold a mapping reference across
	 *  MapKey() calls (array reallocation dangles it - see BuildFallbackMapping).
	 */
	void ApplyKeyToAction(UInputMappingContext* Context, const UInputAction* Action, FName Id, int32 Occurrence = 0);

	/**
	 *  Stores Key for Id and persists it. Returns why it was rejected, or
	 *  Ok. Duplicates on rows other than the inventory row are allowed (the
	 *  UI warns through FindConflicts) - only routing-breaking duplicates are
	 *  refused.
	 */
	ESetKeyResult SetKey(FName Id, FKey Key);

	/**
	 *  Other rows already bound to Key (empty when unique). Used for the
	 *  conflict warning; SetKey decides what is rejected.
	 */
	TArray<FName> FindConflicts(FName Id, FKey Key);

	/** Restores every default and persists. */
	void ResetToDefaults();

	/** Re-reads the persisted layer (tests, explicit reload). */
	void LoadFromConfig();

	/** Writes the current bindings into the user layer of GEngineIni. */
	void SaveToConfig();

	/**
	 *  True while the settings menu is waiting for the next key. The player
	 *  controller suspends its own hardcoded shortcuts (pause/creator/
	 *  inventory) for that window so a captured key cannot trigger them.
	 */
	bool IsCapturing();
	void SetCapturing(bool bCapturing);
}
