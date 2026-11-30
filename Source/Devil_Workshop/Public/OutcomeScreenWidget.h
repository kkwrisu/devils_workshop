#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "OutcomeScreenWidget.generated.h"

class UButton;
class UCanvasPanel;
class UImage;
class UTextBlock;
class UVerticalBox;
class UFont;

UCLASS()
class DEVIL_WORKSHOP_API UOutcomeScreenWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UOutcomeScreenWidget(const FObjectInitializer& ObjectInitializer);

	void ConfigureScreen(const FText& Title, bool bShowMenuActions);
	void SetFadeProgress(float BackgroundAlpha, float ContentAlpha);

protected:
	virtual void NativeConstruct() override;

private:
	UFUNCTION()
	void ReturnToMainMenu();

	UFUNCTION()
	void QuitGame();

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UImage> BackgroundImage;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> ContentBox;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> MainMenuButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(Transient)
	TObjectPtr<UFont> MenuFont;

	bool bShowMenuActions = false;
};
