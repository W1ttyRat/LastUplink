// The settings page: display, graphics, mouse, field of view and volume.

#include "SUplinkSettings.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Scalability.h"
#include "Styling/CoreStyle.h"
#include "UplinkSettings.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

static UGameUserSettings& Video()
{
	return *UGameUserSettings::GetGameUserSettings();
}

static void ApplyVideo()
{
	Video().ApplyNonResolutionSettings();
	Video().SaveSettings();
}

void SUplinkSettings::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	Mode = Video().GetFullscreenMode();
	Resolution = Video().GetScreenResolution();

	const TSharedRef<SVerticalBox> Left = SNew(SVerticalBox);
	const TSharedRef<SVerticalBox> Right = SNew(SVerticalBox);
	const auto Add = [](const TSharedRef<SVerticalBox>& Column, const TSharedRef<SWidget>& Widget) { Column->AddSlot().AutoHeight().Padding(0.f, 4.f)[Widget]; };
	const TArray<FString> OffOn = { TEXT("Off"), TEXT("On") };

	// --- Display ---
	Add(Left, MakeTitle(TEXT("Display")));
	// Same order as EWindowMode
	Add(Left, MakeChoice(TEXT("Display mode"), { TEXT("Fullscreen"), TEXT("Borderless"), TEXT("Windowed") },
		[this]() { return int32(Mode); }, [this](int32 Index) { Mode = EWindowMode::ConvertIntToWindowMode(Index); }));

	TArray<FIntPoint> Sizes;
	UKismetSystemLibrary::GetSupportedFullscreenResolutions(Sizes);
	Sizes.AddUnique(Resolution);
	Sizes.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
	TArray<FString> SizeNames;
	for (const FIntPoint& Size : Sizes)
	{
		SizeNames.Add(FString::Printf(TEXT("%d x %d"), Size.X, Size.Y));
	}
	const TSharedRef<SWidget> SizeRow = MakeChoice(TEXT("Resolution"), SizeNames,
		[this, Sizes]() { return Sizes.Find(Resolution); }, [this, Sizes](int32 Index) { Resolution = Sizes[Index]; }, TEXT("Desktop"));
	// Borderless always fills the desktop
	SizeRow->SetEnabled(TAttribute<bool>::CreateSPLambda(this, [this]() { return Mode != EWindowMode::WindowedFullscreen; }));
	Add(Left, SizeRow);
	Add(Left, SNew(SButton).HAlign(HAlign_Center).ContentPadding(FMargin(0.f, 6.f)).OnClicked(this, &SUplinkSettings::ApplyDisplay)
		.IsEnabled_Lambda([this]()
		{
			return Mode != Video().GetFullscreenMode() || (Mode != EWindowMode::WindowedFullscreen && Resolution != Video().GetScreenResolution());
		})
		[
			SNew(STextBlock).Text(FText::FromString(TEXT("Apply display mode and resolution"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
		]);
	Add(Left, MakeChoice(TEXT("VSync"), OffOn, []() { return int32(Video().IsVSyncEnabled()); },
		[](int32 Index) { Video().SetVSyncEnabled(Index == 1); ApplyVideo(); }));
	const TArray<int32> Limits = { 0, 30, 60, 90, 120, 144, 165, 240 };
	TArray<FString> LimitNames;
	for (const int32 Limit : Limits)
	{
		LimitNames.Add(Limit ? FString::Printf(TEXT("%d FPS"), Limit) : TEXT("Unlimited"));
	}
	Add(Left, MakeChoice(TEXT("Frame rate limit"), LimitNames, [Limits]() { return Limits.Find(FMath::RoundToInt32(Video().GetFrameRateLimit())); },
		[Limits](int32 Index) { Video().SetFrameRateLimit(Limits[Index]); ApplyVideo(); }));

	// --- Mouse, view and sound ---
	UUplinkSettings& Mine = UUplinkSettings::Get();
	const auto Decimal = [](float Value) { return FString::Printf(TEXT("%.2f"), Value); };
	Add(Left, MakeTitle(TEXT("Mouse")));
	Add(Left, MakeSlider(TEXT("Sensitivity"), Mine.MouseSensitivity, 0.05f, 5.f, 0.05f, Decimal));
	Add(Left, MakeSlider(TEXT("Aiming sensitivity"), Mine.AimSensitivity, 0.1f, 2.f, 0.05f, Decimal));
	Add(Left, MakeChoice(TEXT("Invert vertical"), OffOn, [&Mine]() { return int32(Mine.bInvertMouseY); },
		[&Mine](int32 Index) { Mine.bInvertMouseY = Index == 1; Mine.SaveConfig(); }));
	Add(Left, MakeTitle(TEXT("View and sound")));
	Add(Left, MakeSlider(TEXT("Field of view"), Mine.FieldOfView, UUplinkSettings::MinFOV, UUplinkSettings::MaxFOV, 1.f,
		[](float Value) { return FString::FromInt(FMath::RoundToInt32(Value)); }));
	Add(Left, MakeSlider(TEXT("Volume"), Mine.MasterVolume, 0.f, 1.f, 0.05f,
		[](float Value) { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt32(Value * 100.f)); }));

	// --- Graphics ---
	const TArray<FString> Levels = { TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic") };
	Add(Right, MakeTitle(TEXT("Graphics")));
	// The engine's presets also change the render scale, which has its own row here
	Add(Right, MakeChoice(TEXT("Overall quality"), Levels,
		[]()
		{
			const Scalability::FQualityLevels Now = Scalability::GetQualityLevels();
			Scalability::FQualityLevels Preset;
			Preset.SetFromSingleQualityLevel(Now.ShadowQuality);
			Preset.ResolutionQuality = Now.ResolutionQuality;
			return Preset == Now ? Now.ShadowQuality : INDEX_NONE;
		},
		[](int32 Index)
		{
			const float Scale = Scalability::GetQualityLevels().ResolutionQuality;
			Video().SetOverallScalabilityLevel(Index);
			Video().SetResolutionScaleValueEx(Scale);
			ApplyVideo();
		}));
	const TArray<int32> Scales = { 0, 50, 60, 70, 80, 90, 100 };
	TArray<FString> ScaleNames;
	for (const int32 Scale : Scales)
	{
		ScaleNames.Add(Scale ? FString::Printf(TEXT("%d%%"), Scale) : TEXT("Auto"));
	}
	Add(Right, MakeChoice(TEXT("Render scale"), ScaleNames,
		[Scales]() { return Scales.Find(FMath::RoundToInt32(Scalability::GetQualityLevels().ResolutionQuality)); },
		[Scales](int32 Index) { Video().SetResolutionScaleValueEx(Scales[Index]); ApplyVideo(); }));

	struct FQualityRow
	{
		const TCHAR* Label;
		int32 (UGameUserSettings::*Get)() const;
		void (UGameUserSettings::*Set)(int32);
	};
	for (const FQualityRow& Row : {
		FQualityRow{ TEXT("Textures"), &UGameUserSettings::GetTextureQuality, &UGameUserSettings::SetTextureQuality },
		FQualityRow{ TEXT("Shadows"), &UGameUserSettings::GetShadowQuality, &UGameUserSettings::SetShadowQuality },
		FQualityRow{ TEXT("Global illumination"), &UGameUserSettings::GetGlobalIlluminationQuality, &UGameUserSettings::SetGlobalIlluminationQuality },
		FQualityRow{ TEXT("Reflections"), &UGameUserSettings::GetReflectionQuality, &UGameUserSettings::SetReflectionQuality },
		FQualityRow{ TEXT("Anti-aliasing"), &UGameUserSettings::GetAntiAliasingQuality, &UGameUserSettings::SetAntiAliasingQuality },
		FQualityRow{ TEXT("Effects"), &UGameUserSettings::GetVisualEffectQuality, &UGameUserSettings::SetVisualEffectQuality },
		FQualityRow{ TEXT("Post processing"), &UGameUserSettings::GetPostProcessingQuality, &UGameUserSettings::SetPostProcessingQuality },
		FQualityRow{ TEXT("Shading"), &UGameUserSettings::GetShadingQuality, &UGameUserSettings::SetShadingQuality },
		FQualityRow{ TEXT("View distance"), &UGameUserSettings::GetViewDistanceQuality, &UGameUserSettings::SetViewDistanceQuality } })
	{
		Add(Right, MakeChoice(Row.Label, Levels, [Row]() { return (Video().*Row.Get)(); },
			[Row](int32 Index) { (Video().*Row.Set)(Index); ApplyVideo(); }));
	}

	ChildSlot
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12.f, 0.f)[Left]
		+ SHorizontalBox::Slot().FillWidth(1.f).Padding(12.f, 0.f)[Right]
	];
}

int32 SUplinkSettings::Step(int32 Current, int32 Direction, int32 Num)
{
	if (Current < 0 || Current >= Num)
	{
		return Direction > 0 ? 0 : Num - 1;
	}
	return (Current + Direction + Num) % Num;
}

TSharedRef<SWidget> SUplinkSettings::MakeTitle(const TCHAR* Label) const
{
	return SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 20));
}

TSharedRef<SWidget> SUplinkSettings::MakeRow(const TCHAR* Label, const TSharedRef<SWidget>& Control) const
{
	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Text(FText::FromString(Label)).Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(260.f).HeightOverride(34.f)[Control]
		];
}

TSharedRef<SWidget> SUplinkSettings::MakeChoice(const TCHAR* Label, const TArray<FString>& Names, TFunction<int32()> Get, TFunction<void(int32)> Set, const FString& Other)
{
	const auto MakeArrow = [Get, Set, Num = Names.Num()](const TCHAR* Arrow, int32 Direction)
	{
		return SNew(SButton).HAlign(HAlign_Center).VAlign(VAlign_Center).ContentPadding(FMargin(12.f, 0.f))
			.OnClicked_Lambda([Get, Set, Num, Direction]() { Set(Step(Get(), Direction, Num)); return FReply::Handled(); })
			[
				SNew(STextBlock).Text(FText::FromString(Arrow)).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
			];
	};
	return MakeRow(Label,
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()[MakeArrow(TEXT("<"), -1)]
		+ SHorizontalBox::Slot().FillWidth(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).Text_Lambda([Names, Get, Other]()
			{
				const int32 Index = Get();
				return FText::FromString(Names.IsValidIndex(Index) ? Names[Index] : Other);
			})
		]
		+ SHorizontalBox::Slot().AutoWidth()[MakeArrow(TEXT(">"), 1)]);
}

TSharedRef<SWidget> SUplinkSettings::MakeSlider(const TCHAR* Label, float& Value, float Min, float Max, float StepSize, TFunction<FString(float)> Format)
{
	// Value lives in the settings object, which is never destroyed while the game runs
	const FSimpleDelegate Save = FSimpleDelegate::CreateLambda([]() { UUplinkSettings::Get().SaveConfig(); });
	return MakeRow(Label,
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
		[
			SNew(SSlider).MinValue(Min).MaxValue(Max).StepSize(StepSize).MouseUsesStep(true)
			.Value_Lambda([&Value]() { return Value; })
			.OnValueChanged_Lambda([this, &Value](float NewValue)
			{
				Value = NewValue;
				UUplinkSettings::Get().ApplyVolume(Owner.IsValid() ? Owner->GetWorld() : nullptr);
			})
			.OnMouseCaptureEnd(Save).OnControllerCaptureEnd(Save)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SBox).WidthOverride(56.f).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14)).Text_Lambda([&Value, Format]() { return FText::FromString(Format(Value)); })
			]
		]);
}

FReply SUplinkSettings::ApplyDisplay()
{
	if (Mode == EWindowMode::WindowedFullscreen)
	{
		Resolution = Video().GetDesktopResolution();
	}
	Video().SetFullscreenMode(Mode);
	Video().SetScreenResolution(Resolution);
	Video().ApplyResolutionSettings(false);
	Video().ConfirmVideoMode();
	Video().SaveSettings();
	return FReply::Handled();
}
