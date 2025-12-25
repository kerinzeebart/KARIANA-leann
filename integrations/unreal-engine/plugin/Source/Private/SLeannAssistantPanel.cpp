// Copyright LEANN Project. All Rights Reserved.

#include "SLeannAssistantPanel.h"
#include "LeannHttpClient.h"

#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Images/SImage.h"
#include "EditorStyleSet.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformProcess.h"
#include "SourceCodeNavigation.h"
#include "Async/Async.h"

#define LOCTEXT_NAMESPACE "SLeannAssistantPanel"

void SLeannAssistantPanel::Construct(const FArguments& InArgs)
{
	// Create HTTP client
	HttpClient = MakeShareable(new FLeannHttpClient());
	HttpClient->SetBaseUrl(ServerUrl);

	ChildSlot
	[
		SNew(SVerticalBox)

		// Toolbar
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(4.0f)
		[
			CreateToolbar()
		]

		// Main content - Splitter between search and chat
		+ SVerticalBox::Slot()
		.FillHeight(1.0f)
		[
			SNew(SSplitter)
			.Orientation(Orient_Horizontal)

			// Left panel - Search
			+ SSplitter::Slot()
			.Value(0.5f)
			[
				CreateSearchPanel()
			]

			// Right panel - Chat
			+ SSplitter::Slot()
			.Value(0.5f)
			[
				CreateChatPanel()
			]
		]

		// Status bar
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			CreateStatusBar()
		]
	];

	// Check initial status
	RefreshStatus();
}

SLeannAssistantPanel::~SLeannAssistantPanel()
{
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateToolbar()
{
	return SNew(SHorizontalBox)

		// Server URL input
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.VAlign(VAlign_Center)
		.Padding(4.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ServerLabel", "Server:"))
		]

		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		.Padding(4.0f, 0.0f)
		[
			SNew(SEditableTextBox)
			.Text(FText::FromString(ServerUrl))
			.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type)
			{
				ServerUrl = Text.ToString();
				HttpClient->SetBaseUrl(ServerUrl);
				RefreshStatus();
			})
		]

		// Refresh button
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(4.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("RefreshBtn", "Refresh"))
			.OnClicked_Lambda([this]() -> FReply
			{
				RefreshStatus();
				return FReply::Handled();
			})
		]

		// Build Index button
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(4.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("BuildIndexBtn", "Build Index"))
			.OnClicked_Lambda([this]() -> FReply
			{
				OnBuildIndexClicked();
				return FReply::Handled();
			})
		]

		// Clear Chat button
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(4.0f, 0.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("ClearChatBtn", "Clear Chat"))
			.OnClicked_Lambda([this]() -> FReply
			{
				ClearChat();
				return FReply::Handled();
			})
		];
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateSearchPanel()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(4.0f)
		[
			SNew(SVerticalBox)

			// Header
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("SearchHeader", "Semantic Search"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			// Search input
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(SearchInputBox, SEditableTextBox)
					.HintText(LOCTEXT("SearchHint", "Enter search query..."))
					.OnTextCommitted(this, &SLeannAssistantPanel::OnSearchSubmitted)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("SearchBtn", "Search"))
					.OnClicked_Lambda([this]() -> FReply
					{
						PerformSearch(SearchInputBox->GetText().ToString());
						return FReply::Handled();
					})
				]
			]

			// Separator
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f)
			[
				SNew(SSeparator)
			]

			// Results
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SAssignNew(SearchResultsBox, SScrollBox)
			]
		];
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateChatPanel()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(4.0f)
		[
			SNew(SVerticalBox)

			// Header
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ChatHeader", "AI Chat"))
				.Font(FAppStyle::GetFontStyle("BoldFont"))
			]

			// Chat history
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			.Padding(4.0f)
			[
				SAssignNew(ChatHistoryBox, SScrollBox)
			]

			// Separator
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f)
			[
				SNew(SSeparator)
			]

			// Chat input
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(4.0f)
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(ChatInputBox, SMultiLineEditableTextBox)
					.HintText(LOCTEXT("ChatHint", "Ask a question about your project..."))
					.AutoWrapText(true)
					.Padding(4.0f)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Bottom)
				.Padding(4.0f, 0.0f, 0.0f, 0.0f)
				[
					SNew(SButton)
					.Text(LOCTEXT("SendBtn", "Send"))
					.OnClicked_Lambda([this]() -> FReply
					{
						FString Message = ChatInputBox->GetText().ToString();
						if (!Message.IsEmpty())
						{
							SendChatMessage(Message);
							ChatInputBox->SetText(FText::GetEmpty());
						}
						return FReply::Handled();
					})
				]
			]
		];
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateStatusBar()
{
	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(4.0f)
		[
			SNew(SHorizontalBox)

			// Connection status
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SAssignNew(StatusText, STextBlock)
				.Text(LOCTEXT("StatusDisconnected", "Disconnected"))
				.ColorAndOpacity(FLinearColor::Red)
			]

			// Separator
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.Padding(8.0f, 0.0f)
			[
				SNew(SSeparator)
				.Orientation(Orient_Vertical)
			]

			// Index info
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			.Padding(4.0f, 0.0f)
			[
				SAssignNew(IndexInfoText, STextBlock)
				.Text(LOCTEXT("IndexInfoEmpty", "No index loaded"))
			]
		];
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateSearchResultWidget(const FLeannSearchResult& Result)
{
	// Extract filename from path
	FString FileName = FPaths::GetCleanFilename(Result.FilePath);

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8.0f)
		[
			SNew(SVerticalBox)

			// File name and score
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "HoverHintOnly")
					.OnClicked_Lambda([this, FilePath = Result.FilePath, LineNum = Result.LineStart]() -> FReply
					{
						OnFileClicked(FilePath, LineNum);
						return FReply::Handled();
					})
					[
						SNew(STextBlock)
						.Text(FText::FromString(Result.FilePath))
						.ColorAndOpacity(FLinearColor(0.3f, 0.6f, 1.0f))
						.Font(FAppStyle::GetFontStyle("BoldFont"))
					]
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("ScoreFormat", "Score: {0}"), FText::AsNumber(Result.Score, &FNumberFormattingOptions().SetMaximumFractionalDigits(3))))
					.ColorAndOpacity(FLinearColor::Gray)
				]
			]

			// Line numbers if available
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(Result.LineStart > 0
					? FText::Format(LOCTEXT("LineRange", "Lines {0}-{1}"), FText::AsNumber(Result.LineStart), FText::AsNumber(Result.LineEnd))
					: FText::GetEmpty())
				.ColorAndOpacity(FLinearColor::Gray)
				.Visibility(Result.LineStart > 0 ? EVisibility::Visible : EVisibility::Collapsed)
			]

			// Code preview
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
				.Padding(4.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(Result.Text.Left(500)))
					.AutoWrapText(true)
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
				]
			]
		];
}

TSharedRef<SWidget> SLeannAssistantPanel::CreateChatMessageWidget(const FLeannChatMessage& Message)
{
	FLinearColor BackgroundColor = Message.bIsUser
		? FLinearColor(0.1f, 0.1f, 0.15f)
		: FLinearColor(0.15f, 0.15f, 0.1f);

	FLinearColor TextColor = Message.bIsUser
		? FLinearColor::White
		: FLinearColor(0.9f, 0.95f, 0.85f);

	return SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.BorderBackgroundColor(BackgroundColor)
		.Padding(8.0f)
		[
			SNew(SVerticalBox)

			// Header
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(Message.bIsUser ? LOCTEXT("YouLabel", "You") : LOCTEXT("AssistantLabel", "LEANN"))
					.Font(FAppStyle::GetFontStyle("BoldFont"))
					.ColorAndOpacity(Message.bIsUser ? FLinearColor(0.5f, 0.7f, 1.0f) : FLinearColor(0.5f, 1.0f, 0.5f))
				]

				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SNew(SSpacer)
				]

				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Message.Timestamp.ToString(TEXT("%H:%M"))))
					.ColorAndOpacity(FLinearColor::Gray)
				]
			]

			// Content
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(Message.Content))
				.AutoWrapText(true)
				.ColorAndOpacity(TextColor)
			]

			// Source files (for assistant messages)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 4.0f, 0.0f, 0.0f)
			[
				SNew(SWrapBox)
				.UseAllottedSize(true)
				.Visibility(Message.SourceFiles.Num() > 0 ? EVisibility::Visible : EVisibility::Collapsed)
				+ SWrapBox::Slot()
				.Padding(2.0f)
				[
					SNew(STextBlock)
					.Text(LOCTEXT("SourcesLabel", "Sources:"))
					.ColorAndOpacity(FLinearColor::Gray)
				]
			]
		];
}

void SLeannAssistantPanel::OnSearchSubmitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType == ETextCommit::OnEnter && !Text.IsEmpty())
	{
		PerformSearch(Text.ToString());
	}
}

void SLeannAssistantPanel::OnChatSubmitted(const FText& Text, ETextCommit::Type CommitType)
{
	if (CommitType == ETextCommit::OnEnter && !Text.IsEmpty())
	{
		SendChatMessage(Text.ToString());
	}
}

void SLeannAssistantPanel::PerformSearch(const FString& Query)
{
	if (!bIsConnected)
	{
		return;
	}

	// Clear previous results
	SearchResultsBox->ClearChildren();
	SearchResultsBox->AddSlot()
	[
		SNew(STextBlock)
		.Text(LOCTEXT("Searching", "Searching..."))
		.ColorAndOpacity(FLinearColor::Gray)
	];

	HttpClient->Search(Query, DefaultSearchTopK,
		[this](bool bSuccess, const TArray<FLeannSearchResult>& Results)
		{
			AsyncTask(ENamedThreads::GameThread, [this, bSuccess, Results]()
			{
				OnSearchResultsReceived(bSuccess, Results);
			});
		});
}

void SLeannAssistantPanel::SendChatMessage(const FString& Message)
{
	if (!bIsConnected)
	{
		return;
	}

	// Add user message to history
	AddChatMessage(Message, true);

	// Add thinking indicator
	FLeannChatMessage ThinkingMsg;
	ThinkingMsg.Content = TEXT("Thinking...");
	ThinkingMsg.bIsUser = false;
	ThinkingMsg.Timestamp = FDateTime::Now();

	ChatHistoryBox->AddSlot()
		.Padding(4.0f)
		[
			CreateChatMessageWidget(ThinkingMsg)
		];
	ScrollChatToBottom();

	HttpClient->Chat(Message, DefaultChatTopK,
		[this](bool bSuccess, const FLeannChatResponse& Response)
		{
			AsyncTask(ENamedThreads::GameThread, [this, bSuccess, Response]()
			{
				OnChatResponseReceived(bSuccess, Response);
			});
		});
}

void SLeannAssistantPanel::OnSearchResultsReceived(bool bSuccess, const TArray<FLeannSearchResult>& Results)
{
	SearchResultsBox->ClearChildren();

	if (!bSuccess)
	{
		SearchResultsBox->AddSlot()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("SearchFailed", "Search failed. Check server connection."))
			.ColorAndOpacity(FLinearColor::Red)
		];
		return;
	}

	if (Results.Num() == 0)
	{
		SearchResultsBox->AddSlot()
		[
			SNew(STextBlock)
			.Text(LOCTEXT("NoResults", "No results found."))
			.ColorAndOpacity(FLinearColor::Gray)
		];
		return;
	}

	CurrentSearchResults = Results;

	for (const FLeannSearchResult& Result : Results)
	{
		SearchResultsBox->AddSlot()
			.Padding(0.0f, 0.0f, 0.0f, 8.0f)
			[
				CreateSearchResultWidget(Result)
			];
	}
}

void SLeannAssistantPanel::OnChatResponseReceived(bool bSuccess, const FLeannChatResponse& Response)
{
	// Remove the "thinking" message (last one)
	if (ChatHistoryBox->GetChildren()->Num() > 0)
	{
		ChatHistoryBox->RemoveSlot(ChatHistoryBox->GetChildren()->GetChildAt(ChatHistoryBox->GetChildren()->Num() - 1));
	}

	if (!bSuccess)
	{
		AddChatMessage(TEXT("Sorry, I couldn't process your request. Please check the server connection."), false);
		return;
	}

	AddChatMessage(Response.Response, false, Response.ContextFiles);
}

void SLeannAssistantPanel::OnStatusReceived(bool bSuccess, int32 IndexedFiles, int32 TotalPassages, bool bIsIndexing)
{
	if (bSuccess)
	{
		bIsConnected = true;
		IndexedFileCount = IndexedFiles;
		TotalPassageCount = TotalPassages;
		this->bIsIndexing = bIsIndexing;

		UpdateConnectionStatus(true);

		FString IndexInfo;
		if (bIsIndexing)
		{
			IndexInfo = TEXT("Indexing in progress...");
		}
		else if (TotalPassages > 0)
		{
			IndexInfo = FString::Printf(TEXT("%d files, %d passages indexed"), IndexedFiles, TotalPassages);
		}
		else
		{
			IndexInfo = TEXT("No index. Click 'Build Index' to start.");
		}
		IndexInfoText->SetText(FText::FromString(IndexInfo));
	}
	else
	{
		bIsConnected = false;
		UpdateConnectionStatus(false);
		IndexInfoText->SetText(LOCTEXT("IndexInfoDisconnected", "Cannot connect to server"));
	}
}

void SLeannAssistantPanel::OnBuildIndexClicked()
{
	if (!bIsConnected)
	{
		return;
	}

	HttpClient->BuildIndex(TArray<FString>(),
		[this](bool bSuccess, const FString& Message)
		{
			AsyncTask(ENamedThreads::GameThread, [this, bSuccess, Message]()
			{
				if (bSuccess)
				{
					IndexInfoText->SetText(FText::FromString(Message));
					bIsIndexing = true;

					// Start polling for status updates
					FTimerHandle TimerHandle;
					// Note: In a real implementation, you'd use a timer to poll status
				}
			});
		});
}

void SLeannAssistantPanel::OnFileClicked(const FString& FilePath, int32 LineNumber)
{
	// Try to open the file in the editor
	// First, convert relative path to absolute if needed
	FString FullPath = FilePath;

	if (!FPaths::FileExists(FullPath))
	{
		// Try relative to project
		FullPath = FPaths::ProjectDir() / FilePath;
	}

	if (FPaths::FileExists(FullPath))
	{
		// Open in source code editor
		if (LineNumber > 0)
		{
			FSourceCodeNavigation::OpenSourceFile(FullPath, LineNumber);
		}
		else
		{
			FSourceCodeNavigation::OpenSourceFile(FullPath);
		}
	}
}

void SLeannAssistantPanel::UpdateConnectionStatus(bool bConnected)
{
	if (bConnected)
	{
		StatusText->SetText(LOCTEXT("StatusConnected", "Connected"));
		StatusText->SetColorAndOpacity(FLinearColor::Green);
	}
	else
	{
		StatusText->SetText(LOCTEXT("StatusDisconnected", "Disconnected"));
		StatusText->SetColorAndOpacity(FLinearColor::Red);
	}
}

void SLeannAssistantPanel::AddChatMessage(const FString& Content, bool bIsUser, const TArray<FString>& SourceFiles)
{
	FLeannChatMessage Message;
	Message.Content = Content;
	Message.bIsUser = bIsUser;
	Message.SourceFiles = SourceFiles;
	Message.Timestamp = FDateTime::Now();

	ChatHistory.Add(Message);

	ChatHistoryBox->AddSlot()
		.Padding(4.0f)
		[
			CreateChatMessageWidget(Message)
		];

	ScrollChatToBottom();
}

void SLeannAssistantPanel::ScrollChatToBottom()
{
	ChatHistoryBox->ScrollToEnd();
}

void SLeannAssistantPanel::RefreshStatus()
{
	HttpClient->CheckHealth([this](bool bHealthy, bool bIndexLoaded)
	{
		AsyncTask(ENamedThreads::GameThread, [this, bHealthy, bIndexLoaded]()
		{
			if (bHealthy)
			{
				// Get detailed status
				HttpClient->GetStatus([this](bool bSuccess, int32 IndexedFiles, int32 TotalPassages, bool bIsIndexing)
				{
					AsyncTask(ENamedThreads::GameThread, [this, bSuccess, IndexedFiles, TotalPassages, bIsIndexing]()
					{
						OnStatusReceived(bSuccess, IndexedFiles, TotalPassages, bIsIndexing);
					});
				});
			}
			else
			{
				OnStatusReceived(false, 0, 0, false);
			}
		});
	});
}

void SLeannAssistantPanel::ClearChat()
{
	ChatHistory.Empty();
	ChatHistoryBox->ClearChildren();
}

FString SLeannAssistantPanel::GetCurrentEditorFilePath() const
{
	// This would return the currently active file in the editor
	// Implementation depends on what editor integration you want
	return FString();
}

#undef LOCTEXT_NAMESPACE
