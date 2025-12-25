// Copyright LEANN Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "LeannHttpClient.h"

class SMultiLineEditableTextBox;
class SScrollBox;
class SEditableTextBox;

/**
 * Represents a single message in the chat history
 */
struct FLeannChatMessage
{
	FString Content;
	bool bIsUser;
	TArray<FString> SourceFiles;
	FDateTime Timestamp;
};

/**
 * Main LEANN Assistant Panel Widget
 *
 * Provides:
 * - Semantic search across project files
 * - AI chat with context awareness
 * - Index management
 * - Search history
 */
class LEANNASSISTANT_API SLeannAssistantPanel : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SLeannAssistantPanel) {}
	SLATE_END_ARGS()

	/** Constructs this widget */
	void Construct(const FArguments& InArgs);

	/** Destructor */
	virtual ~SLeannAssistantPanel();

	/** Performs a search and displays results */
	void PerformSearch(const FString& Query);

	/** Sends a chat message */
	void SendChatMessage(const FString& Message);

	/** Refreshes the connection status */
	void RefreshStatus();

	/** Clears the chat history */
	void ClearChat();

	/** Gets the HTTP client */
	TSharedPtr<FLeannHttpClient> GetClient() const { return HttpClient; }

private:
	/** Creates the toolbar section */
	TSharedRef<SWidget> CreateToolbar();

	/** Creates the search panel */
	TSharedRef<SWidget> CreateSearchPanel();

	/** Creates the chat panel */
	TSharedRef<SWidget> CreateChatPanel();

	/** Creates the status bar */
	TSharedRef<SWidget> CreateStatusBar();

	/** Creates a search result widget */
	TSharedRef<SWidget> CreateSearchResultWidget(const FLeannSearchResult& Result);

	/** Creates a chat message widget */
	TSharedRef<SWidget> CreateChatMessageWidget(const FLeannChatMessage& Message);

	/** Callback when search is submitted */
	void OnSearchSubmitted(const FText& Text, ETextCommit::Type CommitType);

	/** Callback when chat is submitted */
	void OnChatSubmitted(const FText& Text, ETextCommit::Type CommitType);

	/** Callback when search results are received */
	void OnSearchResultsReceived(bool bSuccess, const TArray<FLeannSearchResult>& Results);

	/** Callback when chat response is received */
	void OnChatResponseReceived(bool bSuccess, const FLeannChatResponse& Response);

	/** Callback when status is received */
	void OnStatusReceived(bool bSuccess, int32 IndexedFiles, int32 TotalPassages, bool bIsIndexing);

	/** Callback when index build is triggered */
	void OnBuildIndexClicked();

	/** Callback when a file link is clicked */
	void OnFileClicked(const FString& FilePath, int32 LineNumber);

	/** Updates the UI to reflect current connection status */
	void UpdateConnectionStatus(bool bConnected);

	/** Adds a message to the chat history */
	void AddChatMessage(const FString& Content, bool bIsUser, const TArray<FString>& SourceFiles = TArray<FString>());

	/** Scrolls chat to bottom */
	void ScrollChatToBottom();

	/** Gets the current active file path in the editor */
	FString GetCurrentEditorFilePath() const;

private:
	// HTTP client
	TSharedPtr<FLeannHttpClient> HttpClient;

	// UI elements - Search
	TSharedPtr<SEditableTextBox> SearchInputBox;
	TSharedPtr<SScrollBox> SearchResultsBox;

	// UI elements - Chat
	TSharedPtr<SMultiLineEditableTextBox> ChatInputBox;
	TSharedPtr<SScrollBox> ChatHistoryBox;

	// UI elements - Status
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> IndexInfoText;

	// State
	TArray<FLeannSearchResult> CurrentSearchResults;
	TArray<FLeannChatMessage> ChatHistory;
	bool bIsConnected = false;
	bool bIsIndexing = false;
	int32 IndexedFileCount = 0;
	int32 TotalPassageCount = 0;

	// Settings
	FString ServerUrl = TEXT("http://127.0.0.1:8765");
	int32 DefaultSearchTopK = 10;
	int32 DefaultChatTopK = 5;
};
