// Copyright LEANN Project. All Rights Reserved.

#include "LeannAssistantModule.h"
#include "SLeannAssistantPanel.h"
#include "LeannHttpClient.h"

#include "ToolMenus.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"
#include "Widgets/Docking/SDockTab.h"
#include "Framework/Docking/TabManager.h"
#include "LevelEditor.h"
#include "EditorStyleSet.h"

#define LOCTEXT_NAMESPACE "FLeannAssistantModule"

static const FName LeannAssistantTabName("LeannAssistant");

class FLeannAssistantCommands : public TCommands<FLeannAssistantCommands>
{
public:
	FLeannAssistantCommands()
		: TCommands<FLeannAssistantCommands>(
			TEXT("LeannAssistant"),
			NSLOCTEXT("Contexts", "LeannAssistant", "LEANN Assistant"),
			NAME_None,
			FAppStyle::GetAppStyleSetName())
	{
	}

	virtual void RegisterCommands() override
	{
		UI_COMMAND(OpenAssistant, "LEANN Assistant", "Open the LEANN AI Assistant panel", EUserInterfaceActionType::Button, FInputChord(EModifierKey::Control | EModifierKey::Shift, EKeys::L));
	}

public:
	TSharedPtr<FUICommandInfo> OpenAssistant;
};

void FLeannAssistantModule::StartupModule()
{
	// Register commands
	FLeannAssistantCommands::Register();

	PluginCommands = MakeShareable(new FUICommandList);

	PluginCommands->MapAction(
		FLeannAssistantCommands::Get().OpenAssistant,
		FExecuteAction::CreateRaw(this, &FLeannAssistantModule::PluginButtonClicked),
		FCanExecuteAction());

	// Register tab spawner
	FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
		LeannAssistantTabName,
		FOnSpawnTab::CreateLambda([this](const FSpawnTabArgs& Args) -> TSharedRef<SDockTab>
		{
			TSharedRef<SLeannAssistantPanel> Panel = SNew(SLeannAssistantPanel);
			AssistantPanel = Panel;

			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				.Label(LOCTEXT("LeannAssistantTabTitle", "LEANN Assistant"))
				[
					Panel
				];
		}))
		.SetDisplayName(LOCTEXT("LeannAssistantTabTitle", "LEANN Assistant"))
		.SetMenuType(ETabSpawnerMenuType::Hidden)
		.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Outliner"));

	// Register menus
	UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FLeannAssistantModule::RegisterMenus));
}

void FLeannAssistantModule::ShutdownModule()
{
	UToolMenus::UnRegisterStartupCallback(this);
	UToolMenus::UnregisterOwner(this);

	FLeannAssistantCommands::Unregister();

	FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(LeannAssistantTabName);
}

FLeannAssistantModule& FLeannAssistantModule::Get()
{
	return FModuleManager::LoadModuleChecked<FLeannAssistantModule>("LeannAssistant");
}

bool FLeannAssistantModule::IsAvailable()
{
	return FModuleManager::Get().IsModuleLoaded("LeannAssistant");
}

void FLeannAssistantModule::RegisterMenus()
{
	// Owner will be used for cleanup in call to UToolMenus::UnregisterOwner
	FToolMenuOwnerScoped OwnerScoped(this);

	// Add to Window menu
	{
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Window");
		FToolMenuSection& Section = Menu->FindOrAddSection("WindowLayout");
		Section.AddMenuEntryWithCommandList(
			FLeannAssistantCommands::Get().OpenAssistant,
			PluginCommands,
			LOCTEXT("LeannAssistantMenuEntry", "LEANN Assistant"),
			LOCTEXT("LeannAssistantMenuEntryTooltip", "Opens the LEANN AI Assistant panel for semantic code search and chat")
		);
	}

	// Add toolbar button
	{
		UToolMenu* ToolbarMenu = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		FToolMenuSection& Section = ToolbarMenu->FindOrAddSection("PluginTools");

		FToolMenuEntry& Entry = Section.AddEntry(FToolMenuEntry::InitToolBarButton(
			FLeannAssistantCommands::Get().OpenAssistant,
			TAttribute<FText>(),
			TAttribute<FText>(),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.Outliner")
		));
		Entry.SetCommandList(PluginCommands);
	}
}

void FLeannAssistantModule::PluginButtonClicked()
{
	OpenAssistantPanel();
}

void FLeannAssistantModule::OpenAssistantPanel()
{
	FGlobalTabmanager::Get()->TryInvokeTab(LeannAssistantTabName);
}

void FLeannAssistantModule::PerformSearch(const FString& Query)
{
	if (AssistantPanel.IsValid())
	{
		AssistantPanel->PerformSearch(Query);
	}
	else
	{
		OpenAssistantPanel();
		// Need to defer the search until panel is created
		// This is a simplified version - in production you'd want a proper callback
	}
}

void FLeannAssistantModule::SendChatMessage(const FString& Message)
{
	if (AssistantPanel.IsValid())
	{
		AssistantPanel->SendChatMessage(Message);
	}
	else
	{
		OpenAssistantPanel();
	}
}

TSharedRef<SWidget> FLeannAssistantModule::CreateToolbarWidget()
{
	return SNew(SButton)
		.OnClicked_Lambda([this]() -> FReply
		{
			OpenAssistantPanel();
			return FReply::Handled();
		})
		.ToolTipText(LOCTEXT("LeannToolbarTooltip", "Open LEANN Assistant"))
		[
			SNew(SImage)
			.Image(FAppStyle::GetBrush("LevelEditor.Tabs.Outliner"))
		];
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FLeannAssistantModule, LeannAssistant)
