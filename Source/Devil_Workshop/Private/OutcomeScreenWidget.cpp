#include "OutcomeScreenWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/Border.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "Fonts/SlateFontInfo.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Styling/SlateBrush.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FLinearColor ScreenBlack(0.0f, 0.0f, 0.0f, 1.0f);
	const FLinearColor PanelTint(0.12f, 0.035f, 0.025f, 0.97f);
	const FLinearColor ButtonTint(0.23f, 0.07f, 0.045f, 1.0f);
	const FLinearColor ButtonHoverTint(0.38f, 0.12f, 0.07f, 1.0f);
	const FLinearColor ButtonPressedTint(0.12f, 0.035f, 0.025f, 1.0f);
	const FLinearColor TextTint(0.96f, 0.91f, 0.78f, 1.0f);

	FSlateBrush MakeTintedBrush(const FLinearColor& Tint)
	{
		FSlateBrush Brush;
		if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
		{
			Brush = *WhiteBrush;
		}
		Brush.DrawAs = ESlateBrushDrawType::Box;
		Brush.TintColor = FSlateColor(Tint);
		Brush.Margin = FMargin(0.08f);
		return Brush;
	}
}

UOutcomeScreenWidget::UOutcomeScreenWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	static ConstructorHelpers::FObjectFinder<UFont> RyeFont(
		TEXT("/Game/Fonts/manufactor_consent_rye/Rye-Regular_Font.Rye-Regular_Font"));
	if (RyeFont.Succeeded())
	{
		MenuFont = RyeFont.Object;
	}
}

void UOutcomeScreenWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (!WidgetTree || WidgetTree->RootWidget)
	{
		return;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("OutcomeRoot"));
	WidgetTree->RootWidget = RootCanvas;

	BackgroundImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass(), TEXT("FadeToBlack"));
	if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
	{
		BackgroundImage->SetBrush(*WhiteBrush);
	}
	BackgroundImage->SetColorAndOpacity(FLinearColor(ScreenBlack.R, ScreenBlack.G, ScreenBlack.B, 0.0f));
	if (UCanvasPanelSlot* BackgroundSlot = RootCanvas->AddChildToCanvas(BackgroundImage))
	{
		BackgroundSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 1.0f));
		BackgroundSlot->SetOffsets(FMargin(0.0f));
	}

	USizeBox* Card = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("OutcomeCard"));
	Card->SetWidthOverride(600.0f);
	Card->SetMinDesiredHeight(240.0f);
	if (UCanvasPanelSlot* CardSlot = RootCanvas->AddChildToCanvas(Card))
	{
		CardSlot->SetAnchors(FAnchors(0.5f, 0.5f));
		CardSlot->SetAlignment(FVector2D(0.5f, 0.5f));
		CardSlot->SetAutoSize(true);
	}

	UBorder* CardBackground = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), TEXT("OutcomeCardBackground"));
	if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")))
	{
		CardBackground->SetBrush(*WhiteBrush);
	}
	CardBackground->SetBrushColor(PanelTint);
	CardBackground->SetPadding(FMargin(20.0f));
	Card->AddChild(CardBackground);

	ContentBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("OutcomeContent"));
	CardBackground->SetContent(ContentBox);

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("OutcomeTitle"));
	TitleText->SetColorAndOpacity(FSlateColor(TextTint));
	TitleText->SetJustification(ETextJustify::Center);
	TitleText->SetAutoWrapText(true);
	TitleText->SetFont(MenuFont ? FSlateFontInfo(MenuFont, 42) : FSlateFontInfo());
	if (UVerticalBoxSlot* TitleSlot = ContentBox->AddChildToVerticalBox(TitleText))
	{
		TitleSlot->SetPadding(FMargin(24.0f, 22.0f, 24.0f, 28.0f));
		TitleSlot->SetHorizontalAlignment(HAlign_Fill);
	}

	FButtonStyle ButtonStyle;
	ButtonStyle.SetNormal(MakeTintedBrush(ButtonTint));
	ButtonStyle.SetHovered(MakeTintedBrush(ButtonHoverTint));
	ButtonStyle.SetPressed(MakeTintedBrush(ButtonPressedTint));
	ButtonStyle.SetNormalPadding(FMargin(8.0f, 6.0f));
	ButtonStyle.SetPressedPadding(FMargin(8.0f, 8.0f, 8.0f, 4.0f));

	auto AddActionButton = [this, &ButtonStyle](const FName WidgetName, const FText& Label)
	{
		USizeBox* ButtonSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		ButtonSize->SetWidthOverride(440.0f);
		ButtonSize->SetHeightOverride(64.0f);
		if (UVerticalBoxSlot* ContainerSlot = ContentBox->AddChildToVerticalBox(ButtonSize))
		{
			ContainerSlot->SetHorizontalAlignment(HAlign_Center);
			ContainerSlot->SetPadding(FMargin(16.0f, 0.0f, 16.0f, 14.0f));
		}

		UButton* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), WidgetName);
		Button->SetStyle(ButtonStyle);
		ButtonSize->AddChild(Button);

		UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
		LabelText->SetText(Label);
		LabelText->SetColorAndOpacity(FSlateColor(TextTint));
		LabelText->SetJustification(ETextJustify::Center);
		LabelText->SetFont(MenuFont ? FSlateFontInfo(MenuFont, 22) : FSlateFontInfo());
		Button->AddChild(LabelText);
		return Button;
	};

	MainMenuButton = AddActionButton(TEXT("ReturnToMenuButton"), FText::FromString(TEXT("Menu Principal")));
	MainMenuButton->OnClicked.AddDynamic(this, &UOutcomeScreenWidget::ReturnToMainMenu);
	QuitButton = AddActionButton(TEXT("QuitGameButton"), FText::FromString(TEXT("Sair do Jogo")));
	QuitButton->OnClicked.AddDynamic(this, &UOutcomeScreenWidget::QuitGame);

	ConfigureScreen(FText::GetEmpty(), false);
	SetFadeProgress(0.0f, 0.0f);
}

void UOutcomeScreenWidget::ConfigureScreen(const FText& Title, bool bInShowMenuActions)
{
	bShowMenuActions = bInShowMenuActions;
	if (TitleText)
	{
		TitleText->SetText(Title);
	}
	if (MainMenuButton)
	{
		MainMenuButton->SetVisibility(bShowMenuActions ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (QuitButton)
	{
		QuitButton->SetVisibility(bShowMenuActions ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UOutcomeScreenWidget::SetFadeProgress(float BackgroundAlpha, float ContentAlpha)
{
	if (BackgroundImage)
	{
		BackgroundImage->SetColorAndOpacity(FLinearColor(ScreenBlack.R, ScreenBlack.G, ScreenBlack.B,
			FMath::Clamp(BackgroundAlpha, 0.0f, 1.0f)));
	}
	if (ContentBox)
	{
		ContentBox->SetRenderOpacity(FMath::Clamp(ContentAlpha, 0.0f, 1.0f));
	}
}

void UOutcomeScreenWidget::ReturnToMainMenu()
{
	if (UWorld* World = GetWorld())
	{
		UGameplayStatics::SetGamePaused(World, false);
		UGameplayStatics::OpenLevel(World, FName(TEXT("MenuScene")));
	}
}

void UOutcomeScreenWidget::QuitGame()
{
	if (APlayerController* PlayerController = GetOwningPlayer())
	{
		UKismetSystemLibrary::QuitGame(this, PlayerController, EQuitPreference::Quit, false);
	}
}
