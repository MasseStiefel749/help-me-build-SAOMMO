// Copyright Epic Games, Inc. All Rights Reserved.

#include "KeybindSettings.h"

#include "EnhancedActionKeyMapping.h"
#include "InputMappingContext.h"
#include "Misc/ConfigCacheIni.h"

namespace
{
	/** User layer the bindings live in (same GEngineIni choice as RayTracingSettings). */
	const TCHAR* ConfigSection = TEXT("SAOMMO.Keybinds");

	/** Inventory id - the one row whose key has to be globally unique (header explains why). */
	const FName InventoryId(TEXT("Inventory"));

	/**
	 *  Keys that never reach an action: AMainPlayerController::InputKey
	 *  consumes them for its own shortcuts (pause + character creator), so
	 *  binding them would silently do nothing.
	 */
	bool IsBindable(const FKey& Key)
	{
		return Key.IsValid() && Key != EKeys::Invalid && Key != EKeys::Escape && Key != EKeys::C;
	}

	/** Current bindings, loaded lazily from config on first use. */
	TMap<FName, FKey> GCurrent;
	bool bRegistryLoaded = false;

	/** Capture flag shared with the settings menu and the player controller. */
	bool bCapturing = false;

	void EnsureLoaded()
	{
		if (!bRegistryLoaded)
		{
			SAOMMOKeybinds::LoadFromConfig();
		}
	}
}

namespace SAOMMOKeybinds
{
	const TArray<FBinding>& GetRegistry()
	{
		// Menu order = config order. Labels are registered in
		// player-string-inventory.md with the rest of the UI strings.
		static const TArray<FBinding> Registry =
		{
			{ FName(TEXT("Sprint")), FText::FromString(TEXT("Sprinten")), EKeys::LeftShift },
			{ FName(TEXT("Jump")), FText::FromString(TEXT("Springen")), EKeys::SpaceBar },
			{ FName(TEXT("Attack")), FText::FromString(TEXT("Angriff")), EKeys::LeftMouseButton },
			{ FName(TEXT("Interact")), FText::FromString(TEXT("Interagieren")), EKeys::E },
			{ FName(TEXT("Inventory")), FText::FromString(TEXT("Inventar")), EKeys::I },
			{ FName(TEXT("ToggleCamera")), FText::FromString(TEXT("Kamera wechseln")), EKeys::V },
		};
		return Registry;
	}

	FKey GetDefaultKey(FName Id)
	{
		for (const FBinding& Binding : GetRegistry())
		{
			if (Binding.Id == Id)
			{
				return Binding.Default;
			}
		}
		return EKeys::Invalid;
	}

	FKey GetKey(FName Id)
	{
		EnsureLoaded();
		if (const FKey* Found = GCurrent.Find(Id))
		{
			return *Found;
		}
		return GetDefaultKey(Id);
	}

	void LoadFromConfig()
	{
		GCurrent.Reset();
		for (const FBinding& Binding : GetRegistry())
		{
			FKey Key = Binding.Default;
			FString Stored;
			if (GConfig && GConfig->GetString(ConfigSection, *Binding.Id.ToString(), Stored, GEngineIni))
			{
				const FKey Parsed(*Stored);
				// A stored value that is no longer bindable (hand-edited ini,
				// key reserved in a later version) falls back to the default.
				if (IsBindable(Parsed))
				{
					Key = Parsed;
				}
			}
			GCurrent.Add(Binding.Id, Key);
		}
		bRegistryLoaded = true;
	}

	void SaveToConfig()
	{
		if (!GConfig)
		{
			return;
		}
		EnsureLoaded();
		for (const FBinding& Binding : GetRegistry())
		{
			GConfig->SetString(ConfigSection, *Binding.Id.ToString(), *GetKey(Binding.Id).ToString(), GEngineIni);
		}
		GConfig->Flush(false, GEngineIni);
	}

	ESetKeyResult SetKey(FName Id, FKey Key)
	{
		EnsureLoaded();
		const bool bKnown = GetRegistry().ContainsByPredicate([&Id](const FBinding& Binding) { return Binding.Id == Id; });
		if (!bKnown)
		{
			return ESetKeyResult::UnknownBinding;
		}
		if (!IsBindable(Key))
		{
			return ESetKeyResult::InvalidKey;
		}
		// The inventory row is routed outside the mapping contexts (raw key in
		// PlayerController::InputKey + key-state check on IA_Interact), so a
		// duplicate would fire two actions from one press.
		if (Id == InventoryId && !FindConflicts(Id, Key).IsEmpty())
		{
			return ESetKeyResult::InventoryConflict;
		}
		GCurrent.Add(Id, Key);
		SaveToConfig();
		return ESetKeyResult::Ok;
	}

	TArray<FName> FindConflicts(FName Id, FKey Key)
	{
		TArray<FName> Conflicts;
		for (const FBinding& Binding : GetRegistry())
		{
			if (Binding.Id != Id && GetKey(Binding.Id) == Key)
			{
				Conflicts.Add(Binding.Id);
			}
		}
		return Conflicts;
	}

	void ResetToDefaults()
	{
		GCurrent.Reset();
		for (const FBinding& Binding : GetRegistry())
		{
			GCurrent.Add(Binding.Id, Binding.Default);
		}
		bRegistryLoaded = true;
		SaveToConfig();
	}

	void ApplyKeyToAction(UInputMappingContext* Context, const UInputAction* Action, FName Id, int32 Occurrence)
	{
		if (!Context || !Action || Occurrence < 0)
		{
			return;
		}
		const FKey Key = GetKey(Id);
		if (!Key.IsValid())
		{
			return;
		}
		const int32 NumMappings = Context->GetMappings().Num();
		int32 Seen = 0;
		for (int32 Index = 0; Index < NumMappings; ++Index)
		{
			FEnhancedActionKeyMapping& Mapping = Context->GetMapping(Index);
			if (Mapping.Action == Action)
			{
				if (Seen == Occurrence)
				{
					Mapping.Key = Key;
					return;
				}
				++Seen;
			}
		}
	}

	bool IsCapturing()
	{
		return bCapturing;
	}

	void SetCapturing(bool bCapturingFlag)
	{
		bCapturing = bCapturingFlag;
	}
}
