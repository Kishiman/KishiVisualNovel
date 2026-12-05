#include "Player/KishiVNPlayerWidgetBase.h"

#include "Player/RpyScriptInterpreter.h"
#include "Player/RpyScriptInterpreterBaseManager.h"
#include "Save/RpySaveMenu.h"
#include "Components/ActorComponent.h"
#include "Components/Widget.h"
#include "GameFramework/Actor.h"
#include "Blueprint/WidgetTree.h"
#include "UObject/UnrealType.h"
#include "Session/RpySession.h"
#include "Player/KishiRpyWidgetReflection.h"

namespace
{
	template <typename TManagerInterface>
	UUserWidget *FindManagerWidget(const TArray<UWidget *> &Widgets, const TCHAR *RoleName, bool bWarnOnMissing)
	{
		UUserWidget *FoundWidget = nullptr;
		for (UWidget *Widget : Widgets)
		{
			if (!IsValid(Widget) || !Widget->GetClass()->ImplementsInterface(TManagerInterface::UClassType::StaticClass()))
			{
				continue;
			}

			UUserWidget *ManagerWidget = Cast<UUserWidget>(Widget);
			if (!ManagerWidget)
			{
				UE_LOG(LogTemp, Warning, TEXT("VN Player Interpreter: %s manager interface is implemented by '%s', which is not a UserWidget."), RoleName, *Widget->GetName());
				continue;
			}

			if (FoundWidget)
			{
				UE_LOG(LogTemp, Warning, TEXT("VN Player Interpreter: Multiple %s manager widgets found ('%s' and '%s'); using the first."), RoleName, *FoundWidget->GetName(), *ManagerWidget->GetName());
				continue;
			}

			FoundWidget = ManagerWidget;
		}

		if (!FoundWidget && bWarnOnMissing)
		{
			UE_LOG(LogTemp, Warning, TEXT("VN Player Interpreter: No %s manager widget found. Add a UserWidget that implements the %s manager interface to this widget tree."), RoleName, RoleName);
		}
		return FoundWidget;
	}

	/** The first component on Host that implements the manager interface, or None. */
	template <typename TManagerInterface>
	UObject *FindManagerComponent(const AActor *Host, const TCHAR *RoleName)
	{
		if (!IsValid(Host))
			return nullptr;
		UObject *Found = nullptr;
		for (UActorComponent *Component : Host->GetComponents())
		{
			if (!IsValid(Component) || !Component->GetClass()->ImplementsInterface(TManagerInterface::UClassType::StaticClass()))
				continue;
			if (Found)
			{
				UE_LOG(LogTemp, Warning, TEXT("VN Player Interpreter: %s has several %s manager components ('%s' and '%s'); using the first."), *Host->GetName(), RoleName, *Found->GetName(), *Component->GetName());
				continue;
			}
			Found = Component;
		}
		if (Found)
			UE_LOG(LogTemp, Log, TEXT("VN Player Interpreter: using the world-space %s manager %s on %s."), RoleName, *Found->GetName(), *Host->GetName());
		return Found;
	}

	template <typename TInterface>
	TScriptInterface<TInterface> MakeWidgetInterface(UObject *Widget)
	{
		TScriptInterface<TInterface> Result;
		if (IsValid(Widget) && Widget->GetClass()->ImplementsInterface(TInterface::UClassType::StaticClass()))
		{
			Result.SetObject(Widget);
			Result.SetInterface(Cast<TInterface>(Widget));
		}
		return Result;
	}
}

TScriptInterface<IRpyAudioManager> UKishiVNPlayerWidgetBase::GetAudioManager_Implementation() const { return MakeWidgetInterface<IRpyAudioManager>(AudioManager); }
TScriptInterface<IRpyChoiceManager> UKishiVNPlayerWidgetBase::GetChoiceManager_Implementation() const { return MakeWidgetInterface<IRpyChoiceManager>(ChoiceManager); }
TScriptInterface<IRpySceneManager> UKishiVNPlayerWidgetBase::GetSceneManager_Implementation() const { return MakeWidgetInterface<IRpySceneManager>(IsValid(WorldSceneManager) ? WorldSceneManager : SceneManager); }
TScriptInterface<IRpyShowManager> UKishiVNPlayerWidgetBase::GetShowManager_Implementation() const { return MakeWidgetInterface<IRpyShowManager>(IsValid(WorldShowManager) ? WorldShowManager : ShowManager); }
TScriptInterface<IRpyStatementManager> UKishiVNPlayerWidgetBase::GetStatementManager_Implementation() const { return MakeWidgetInterface<IRpyStatementManager>(StatementManager); }

void UKishiVNPlayerWidgetBase::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!IsDesignTime())
		WarnOnInterfaceEventOverrides(this);
	DiscoverManagers(false);
	WireManagers();
}

void UKishiVNPlayerWidgetBase::DiscoverManagers(bool bWarnOnMissing)
{
	TArray<UWidget *> Widgets;
	if (WidgetTree)
	{
		WidgetTree->GetAllWidgets(Widgets);
	}

	// A world-space manager on the VN host replaces the widget of its kind, so a missing widget is then expected.
	WorldSceneManager = FindManagerComponent<IRpySceneManager>(VNHost, TEXT("Scene"));
	WorldShowManager = FindManagerComponent<IRpyShowManager>(VNHost, TEXT("Show"));
	AudioManager = FindManagerWidget<IRpyAudioManager>(Widgets, TEXT("Audio"), bWarnOnMissing);
	ChoiceManager = FindManagerWidget<IRpyChoiceManager>(Widgets, TEXT("Choice"), bWarnOnMissing);
	SceneManager = FindManagerWidget<IRpySceneManager>(Widgets, TEXT("Scene"), bWarnOnMissing && !WorldSceneManager);
	ShowManager = FindManagerWidget<IRpyShowManager>(Widgets, TEXT("Show"), bWarnOnMissing && !WorldShowManager);
	StatementManager = FindManagerWidget<IRpyStatementManager>(Widgets, TEXT("Statement"), bWarnOnMissing);

	// The save menu is optional. A widget named SaveMenu is bound; otherwise find one by interface.
	if (!IsValid(SaveMenu) || !SaveMenu->GetClass()->ImplementsInterface(URpySaveMenu::StaticClass()))
	{
		if (UUserWidget *FoundSaveMenu = FindManagerWidget<IRpySaveMenu>(Widgets, TEXT("Save menu"), false))
			SaveMenu = FoundSaveMenu;
	}
}

void UKishiVNPlayerWidgetBase::WireManagers()
{
	TScriptInterface<IRpyScriptInterpreter> Self;
	Self.SetObject(this);
	Self.SetInterface(Cast<IRpyScriptInterpreter>(this));
	for (UObject *Manager : GetAllManagers())
	{
		IRpyScriptInterpreterBaseManager::Execute_SetInterpreter(Manager, Self);
	}
	if (IsValid(SaveMenu) && SaveMenu->GetClass()->ImplementsInterface(URpySaveMenu::StaticClass()))
	{
		IRpySaveMenu::Execute_SetInterpreter(SaveMenu, Self);
	}
}

TArray<UObject *> UKishiVNPlayerWidgetBase::GetAllManagers() const
{
	TArray<UObject *> Managers;
	for (UObject *Manager : {static_cast<UObject *>(AudioManager), static_cast<UObject *>(ChoiceManager), static_cast<UObject *>(SceneManager),
							 static_cast<UObject *>(ShowManager), static_cast<UObject *>(StatementManager), WorldSceneManager, WorldShowManager})
	{
		if (IsValid(Manager) && Manager->GetClass()->ImplementsInterface(URpyScriptInterpreterBaseManager::StaticClass()))
			Managers.AddUnique(Manager);
	}
	return Managers;
}

void UKishiVNPlayerWidgetBase::SetVNHost_Implementation(AActor *Host)
{
	VNHost = Host;
	DiscoverManagers(false);
	WireManagers();
}

void UKishiVNPlayerWidgetBase::StartUp_Implementation()
{
	DiscoverManagers(true);
	WireManagers();
	bStarted = true;
	OnInterpreterStarted();
}

void UKishiVNPlayerWidgetBase::Shutdown_Implementation()
{
	for (UObject *Manager : GetAllManagers())
	{
		IRpyScriptInterpreterBaseManager::Execute_Reset(Manager);
	}
	if (bSaveMenuVisible)
		IRpyScriptInterpreter::Execute_SetSaveMenuVisible(this, false);
	if (bLoadMenuVisible)
		IRpyScriptInterpreter::Execute_SetLoadMenuVisible(this, false);
	bStarted = false;
	Session = nullptr;
	OnInterpreterShutdown();
}

void UKishiVNPlayerWidgetBase::UpdateSaveMenu(ERpySaveMenuMode MenuMode, bool bVisible)
{
	if (!IsValid(SaveMenu))
		return;
	if (!SaveMenu->GetClass()->ImplementsInterface(URpySaveMenu::StaticClass()))
	{
		UE_LOG(LogTemp, Error, TEXT("%s: save menu %s does not implement IRpySaveMenu. Use a widget derived from VN Save Menu Base."), *GetName(), *GetNameSafe(SaveMenu->GetClass()));
		return;
	}
	if (bVisible)
		IRpySaveMenu::Execute_HandleOpen(SaveMenu, MenuMode);
	// Save and load share the menu: hiding one must not close the other.
	else if (IRpySaveMenu::Execute_GetSaveMenuMode(SaveMenu) == MenuMode)
		IRpySaveMenu::Execute_HandleClose(SaveMenu);
}

void UKishiVNPlayerWidgetBase::SetSaveMenuVisible_Implementation(bool bVisible)
{
	if (bVisible && bLoadMenuVisible)
	{
		bLoadMenuVisible = false;
		OnLoadMenuVisibilityChanged(false);
	}
	bSaveMenuVisible = bVisible;
	UpdateSaveMenu(ERpySaveMenuMode::Save, bVisible);
	OnSaveMenuVisibilityChanged(bVisible);
}

void UKishiVNPlayerWidgetBase::SetLoadMenuVisible_Implementation(bool bVisible)
{
	if (bVisible && bSaveMenuVisible)
	{
		bSaveMenuVisible = false;
		OnSaveMenuVisibilityChanged(false);
	}
	bLoadMenuVisible = bVisible;
	UpdateSaveMenu(ERpySaveMenuMode::Load, bVisible);
	OnLoadMenuVisibilityChanged(bVisible);
}

void UKishiVNPlayerWidgetBase::SetConfigMenuVisible_Implementation(bool bVisible)
{
	bConfigMenuVisible = bVisible;
	OnConfigMenuVisibilityChanged(bVisible);
}

void UKishiVNPlayerWidgetBase::SetBackLogMenuVisible_Implementation(bool bVisible)
{
	bBackLogMenuVisible = bVisible;
	OnBackLogMenuVisibilityChanged(bVisible);
}

void UKishiVNPlayerWidgetBase::SetSession_Implementation(URpySession *InSession)
{
	Session = InSession;
	if (IsValid(Session))
	{
		Session->interpreter.SetObject(this);
		Session->interpreter.SetInterface(Cast<IRpyScriptInterpreter>(this));
	}
}

void UKishiVNPlayerWidgetBase::HandleInstructionComplete_Implementation()
{
	TScriptInterface<IRpyScriptInterpreter> Self;
	Self.SetObject(this);
	Self.SetInterface(Cast<IRpyScriptInterpreter>(this));
	OnInstructionCompleted();
	URpyScriptInterpreterLibrary::HandleInstructionComplete_Default(Self);
}

void UKishiVNPlayerWidgetBase::OnDialogueViseme_Implementation(FName Name, EMouthViseme Viseme, float TimeOffset)
{
	TScriptInterface<IRpyScriptInterpreter> Self;
	Self.SetObject(this);
	Self.SetInterface(Cast<IRpyScriptInterpreter>(this));
	URpyScriptInterpreterLibrary::OnDialogueViseme_Default(Self, Name, Viseme, TimeOffset);
	OnViseme(Name, Viseme, TimeOffset);
}

void UKishiVNPlayerWidgetBase::OnScriptComplete_Implementation()
{
	OnVNScriptCompleted();
}
