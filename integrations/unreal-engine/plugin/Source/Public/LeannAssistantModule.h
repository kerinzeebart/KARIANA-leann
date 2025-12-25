// Copyright LEANN Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

class FToolBarBuilder;
class FMenuBuilder;

/**
 * LEANN Assistant Plugin Module
 *
 * Provides local AI assistant capabilities for Unreal Engine projects
 * using the LEANN vector database for semantic code search and
 * context-aware chat.
 */
class FLeannAssistantModule : public IModuleInterface
{
public:

	/** IModuleInterface implementation */
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;

	/** Gets the module instance */
	static FLeannAssistantModule& Get();

	/** Check if module is loaded */
	static bool IsAvailable();

	/** Opens the LEANN Assistant panel */
	void OpenAssistantPanel();

	/** Performs a semantic search query */
	void PerformSearch(const FString& Query);

	/** Sends a chat message */
	void SendChatMessage(const FString& Message);

	/** Gets the current server status */
	bool IsServerConnected() const { return bServerConnected; }

	/** Gets/Sets the server URL */
	FString GetServerUrl() const { return ServerUrl; }
	void SetServerUrl(const FString& Url) { ServerUrl = Url; }

private:
	/** Registers the menu extensions */
	void RegisterMenus();

	/** Callback for menu button */
	void PluginButtonClicked();

	/** Creates the toolbar extension */
	TSharedRef<class SWidget> CreateToolbarWidget();

private:
	TSharedPtr<class FUICommandList> PluginCommands;
	TSharedPtr<class SLeannAssistantPanel> AssistantPanel;

	FString ServerUrl = TEXT("http://127.0.0.1:8765");
	bool bServerConnected = false;
};
