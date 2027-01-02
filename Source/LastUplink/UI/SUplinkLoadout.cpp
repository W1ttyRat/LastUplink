// The loadout page: click a part of the gun and pick another.

#include "SUplinkLoadout.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "UplinkGunPreview.h"
#include "UplinkPlayerController.h"
#include "UplinkStyle.h"
#include "UplinkWeaponData.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	const TCHAR* LoadoutSection = TEXT("UplinkLoadout");
	const TCHAR* LoadoutKey = TEXT("Parts");

	bool IsOnTop(FName Mount)
	{
		return Mount == "Optic" || Mount == "Muzzle";
	}

	/** An image from a scene capture, whose alpha channel is not filled in */
	class SOpaqueImage : public SImage
	{
	public:
		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
		{
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), GetImageAttribute().Get(), ESlateDrawEffect::IgnoreTextureAlpha);
			return Layer;
		}
	};

	/** The picture of the gun, with a line from each button to its part. Clicking a part is the same as clicking its button, dragging turns the gun. */
	class SGunView : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SGunView) {}
			SLATE_ARGUMENT(UTextureRenderTarget2D*, Picture)
			SLATE_ATTRIBUTE(const AUplinkGunPreview*, Preview)
			SLATE_ATTRIBUTE(FName, Selected)
		SLATE_END_ARGS()

		TMap<FName, TSharedRef<SWidget>> Buttons;
		TDelegate<void(FName)> OnPicked;
		TDelegate<void(float)> OnTurned;

		void Construct(const FArguments& Args)
		{
			Brush.SetResourceObject(Args._Picture);
			Preview = Args._Preview;
			Selected = Args._Selected;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(AUplinkGunPreview::Width, AUplinkGunPreview::Height) * 0.64; }

		virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip, FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
		{
			// The picture's alpha channel is not filled in
			FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(), &Brush, ESlateDrawEffect::IgnoreTextureAlpha);
			const AUplinkGunPreview* Gun = Preview.Get();
			if (!Gun)
			{
				return Layer;
			}
			const FName Hovered = Pick(Mouse);
			for (const TPair<FName, TSharedRef<SWidget>>& Button : Buttons)
			{
				const FGeometry& Label = Button.Value->GetTickSpaceGeometry();
				const FVector2D Size = Label.GetLocalSize();
				const FVector2D Start = GetTickSpaceGeometry().AbsoluteToLocal(Label.LocalToAbsolute(FVector2D(Size.X * 0.5, IsOnTop(Button.Key) ? Size.Y : 0.0)));
				const FVector2D End = Gun->GetPartArea(Button.Key).GetCenter() * Geometry.GetLocalSize();
				const bool bLit = Button.Key == Hovered || Button.Key == Selected.Get() || Button.Value->IsHovered();
				const FLinearColor Colour = bLit ? UplinkStyle::Good : UplinkStyle::Dim;
				FSlateDrawElement::MakeLines(Out, Layer + 1, Geometry.ToPaintGeometry(), TArray<FVector2D>{ Start, End }, ESlateDrawEffect::None, Colour, true, bLit ? 2.f : 1.f);
				FSlateDrawElement::MakeBox(Out, Layer + 2, Geometry.ToPaintGeometry(FVector2D(8.0), FSlateLayoutTransform(End - FVector2D(4.0))),
					FCoreStyle::Get().GetBrush("WhiteBrush"), ESlateDrawEffect::None, Colour);
			}
			return Layer + 2;
		}

		virtual FReply OnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			Mouse = Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) / Geometry.GetLocalSize();
			if (!HasMouseCapture())
			{
				return FReply::Unhandled();
			}
			// A click that shakes a little is still a click
			bDragged |= FVector2D::Distance(Event.GetScreenSpacePosition(), DragStart) > 6.0;
			if (bDragged)
			{
				OnTurned.ExecuteIfBound(-0.4f * Event.GetCursorDelta().X);
			}
			return FReply::Handled();
		}

		virtual void OnMouseLeave(const FPointerEvent& Event) override
		{
			Mouse = FVector2D(-1.0);
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
			{
				return FReply::Unhandled();
			}
			DragStart = Event.GetScreenSpacePosition();
			bDragged = false;
			return FReply::Handled().CaptureMouse(AsShared());
		}

		virtual FReply OnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			if (Event.GetEffectingButton() != EKeys::LeftMouseButton || !HasMouseCapture())
			{
				return FReply::Unhandled();
			}
			const FName Mount = Pick(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) / Geometry.GetLocalSize());
			if (!bDragged && !Mount.IsNone())
			{
				OnPicked.ExecuteIfBound(Mount);
			}
			return FReply::Handled().ReleaseMouseCapture();
		}

		virtual FCursorReply OnCursorQuery(const FGeometry& Geometry, const FPointerEvent& Event) const override
		{
			return Pick(Mouse).IsNone() ? FCursorReply::Cursor(EMouseCursor::GrabHand) : FCursorReply::Cursor(EMouseCursor::Hand);
		}

	private:
		FSlateBrush Brush;
		TAttribute<const AUplinkGunPreview*> Preview;
		TAttribute<FName> Selected;
		FVector2D Mouse = FVector2D(-1.0);
		FVector2D DragStart = FVector2D::ZeroVector;
		bool bDragged = false;

		/** The smallest part under a point, as one can be in front of another */
		FName Pick(const FVector2D& Point) const
		{
			FName Best;
			double BestArea = 0.0;
			if (const AUplinkGunPreview* Gun = Preview.Get())
			{
				for (const TPair<FName, TSharedRef<SWidget>>& Button : Buttons)
				{
					const FBox2D Area = Gun->GetPartArea(Button.Key).ExpandBy(FVector2D(0.008, 0.02));
					if (Area.IsInside(Point) && (Best.IsNone() || Area.GetArea() < BestArea))
					{
						Best = Button.Key;
						BestArea = Area.GetArea();
					}
				}
			}
			return Best;
		}
	};
}

TArray<FName> SUplinkLoadout::Load()
{
	TArray<FString> Names;
	GConfig->GetArray(LoadoutSection, LoadoutKey, Names, GGameUserSettingsIni);
	TArray<FName> Result;
	for (const FString& Name : Names)
	{
		Result.Add(FName(*Name.Left(NAME_SIZE - 1)));
	}
	return Result;
}

void SUplinkLoadout::Construct(const FArguments& Args)
{
	Owner = Args._Owner;
	Chosen = Load();

	Picture.Reset(NewObject<UTextureRenderTarget2D>());
	Picture->RenderTargetFormat = RTF_RGBA8_SRGB;
	Picture->ClearColor = FLinearColor::Black;
	Picture->InitAutoFormat(AUplinkGunPreview::Width, AUplinkGunPreview::Height);

	const TSharedRef<SHorizontalBox> Tabs = SNew(SHorizontalBox);
	for (const TCHAR* Path : { TEXT("/Game/Uplink/Weapons/DA_Rifle.DA_Rifle"), TEXT("/Game/Uplink/Weapons/DA_Smg.DA_Smg"),
		TEXT("/Game/Uplink/Weapons/DA_Shotgun.DA_Shotgun"), TEXT("/Game/Uplink/Weapons/DA_Marksman.DA_Marksman"),
		TEXT("/Game/Uplink/Weapons/DA_Sniper.DA_Sniper"), TEXT("/Game/Uplink/Weapons/DA_Pistol.DA_Pistol") })
	{
		UUplinkWeaponData* Data = LoadObject<UUplinkWeaponData>(nullptr, Path);
		if (!ensure(Data))
		{
			continue;
		}
		Guns.Emplace(Data);
		Tabs->AddSlot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
		[
			SNew(SBox).WidthOverride(220.f)
			[
				SNew(SCheckBox).Style(&UplinkStyle::Option())
				.IsChecked_Lambda([this, Data]() { return Gun == Data ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this, Data](ECheckBoxState) { ShowGun(Data); })
				[
					SNew(STextBlock).Text(Data->DisplayName).Font(UplinkStyle::Bold(18))
				]
			]
		];
	}
	const TSharedRef<SVerticalBox> Stats = SNew(SVerticalBox);
	const auto AddStat = [&Stats](const TSharedRef<SWidget>& Widget) { Stats->AddSlot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)[Widget]; };
	AddStat(UplinkStyle::MakeHeading(TEXT("Gun stats")));
	AddStat(MakeStat(TEXT("Recoil"), TEXT(""), [](const FUplinkWeaponStats& Of) { return Of.RecoilPitch; }, false));
	AddStat(MakeStat(TEXT("Hip spread"), TEXT(""), [](const FUplinkWeaponStats& Of) { return Of.HipSpread; }, false));
	AddStat(MakeStat(TEXT("Aim time"), TEXT(" s"), [](const FUplinkWeaponStats& Of) { return Of.AimSeconds; }, false));
	AddStat(MakeStat(TEXT("Reload time"), TEXT(" s"), [](const FUplinkWeaponStats& Of) { return Of.ReloadSeconds; }, false));
	AddStat(MakeStat(TEXT("Magazine"), TEXT(""), [](const FUplinkWeaponStats& Of) { return float(Of.MagazineSize); }, true));
	AddStat(MakeStat(TEXT("Full damage range"), TEXT(" m"), [](const FUplinkWeaponStats& Of) { return Of.FalloffStart / 100.f; }, true));

	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)[Tabs]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(GunBox, SBox)]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(24.f, 0.f, 0.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().FillHeight(1.f)[SAssignNew(OptionBox, SBox)]
				+ SVerticalBox::Slot().AutoHeight()[Stats]
			]
		]
	];
	if (Guns.Num())
	{
		ShowGun(Guns[0].Get());
	}
}

SUplinkLoadout::~SUplinkLoadout()
{
	if (Preview.IsValid())
	{
		Preview->Destroy();
	}
}

void SUplinkLoadout::Tick(const FGeometry& Geometry, const double Time, const float DeltaTime)
{
	Hovered.Reset();
	for (const TPair<FName, TSharedRef<SWidget>>& Choice : Choices)
	{
		if (Choice.Value->IsHovered() || Choice.Value->HasKeyboardFocus())
		{
			Hovered = Choice.Key;
		}
	}
	if (!Preview.IsValid() && Gun && Owner.IsValid())
	{
		// Out of reach of the level's own lights and effects
		Preview = Owner->GetWorld()->SpawnActor<AUplinkGunPreview>(FVector(0.0, 0.0, -50000.0), FRotator::ZeroRotator);
		if (Preview.IsValid())
		{
			Preview->Show(Gun, Chosen);
		}
	}
	if (Preview.IsValid())
	{
		Preview->Film(Picture.Get());
		// One per frame, and a few rounds because sharp textures take a moment to load
		if (PicturesDrawn < PartPictures.Num() * 30)
		{
			const FPartPicture& Next = *PartPictures[PicturesDrawn++ % PartPictures.Num()];
			Preview->FilmPart(Next.Mesh, Mount, Next.Target.Get());
		}
	}
}

void SUplinkLoadout::ShowGun(const UUplinkWeaponData* NewGun)
{
	Gun = NewGun;
	if (Preview.IsValid())
	{
		Preview->Show(Gun, Chosen);
	}

	TArray<FName> Mounts;
	for (const FUplinkWeaponPart& Option : Gun->Options)
	{
		Mounts.AddUnique(Option.Mount);
	}
	// Left to right along the gun, so the lines do not cross
	const TArray<FName> Order = { "Stock", "Grip", "Optic", "Magazine", "Handguard", "Underbarrel", "Muzzle" };
	Mounts.Sort([&Order](FName A, FName B) { return Order.Find(A) < Order.Find(B); });

	const TSharedRef<SGunView> View = SNew(SGunView).Picture(Picture.Get())
		.Preview_Lambda([this]() { return Preview.Get(); })
		.Selected_Lambda([this]() { return Mount; });
	View->OnPicked.BindSP(this, &SUplinkLoadout::ShowMount);
	View->OnTurned.BindSPLambda(this, [this](float Degrees)
	{
		if (Preview.IsValid())
		{
			Preview->Turn(Degrees);
		}
	});
	const TSharedRef<SHorizontalBox> Top = SNew(SHorizontalBox);
	const TSharedRef<SHorizontalBox> Bottom = SNew(SHorizontalBox);
	for (const FName Name : Mounts)
	{
		const TSharedRef<SWidget> Button = MakeMount(Name);
		View->Buttons.Add(Name, Button);
		(IsOnTop(Name) ? Top : Bottom)->AddSlot().FillWidth(1.f).HAlign(HAlign_Center)[Button];
	}
	GunBox->SetContent(
		SNew(SOverlay)
		+ SOverlay::Slot()[View]
		+ SOverlay::Slot().VAlign(VAlign_Top).Padding(12.f)[Top]
		+ SOverlay::Slot().VAlign(VAlign_Bottom).Padding(12.f)[Bottom]);
	ShowMount(Mounts.Num() ? Mounts[0] : NAME_None);
}

TSharedRef<SWidget> SUplinkLoadout::MakeMount(FName ForMount)
{
	return SNew(SBox).WidthOverride(190.f)
		[
			SNew(SCheckBox).Style(&UplinkStyle::Option())
			.IsChecked_Lambda([this, ForMount]() { return Mount == ForMount ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, ForMount](ECheckBoxState) { ShowMount(ForMount); })
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()[UplinkStyle::MakeHeading(ForMount.ToString())]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(UplinkStyle::Bold(13)).Text_Lambda([this, ForMount]() { return GetPartName(ForMount, Find(ForMount)); })
				]
			]
		];
}

void SUplinkLoadout::ShowMount(FName NewMount)
{
	Mount = NewMount;
	Hovered.Reset();
	Choices.Reset();
	PartPictures.Reset();
	PicturesDrawn = 0;
	const TSharedRef<SVerticalBox> Options = SNew(SVerticalBox);
	const auto Add = [&](const FUplinkWeaponPart* Option)
	{
		Options->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[Choices.Add_GetRef({ Option ? Option->GetId() : NAME_None, MakeOption(Option) }).Value];
	};
	Add(nullptr);
	for (const FUplinkWeaponPart& Option : Gun->Options)
	{
		if (Option.Mount == Mount)
		{
			Add(&Option);
		}
	}
	OptionBox->SetContent(
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)[UplinkStyle::MakeHeading(FString::Printf(TEXT("Choose %s"), *Mount.ToString()))]
		+ SVerticalBox::Slot().AutoHeight()[Options]);
}

FText SUplinkLoadout::GetPartName(FName ForMount, const FUplinkWeaponPart* Option) const
{
	const bool bHasStandard = Gun->Parts.ContainsByPredicate([ForMount](const FUplinkWeaponPart& Other) { return Other.Mount == ForMount; });
	return Option ? Option->DisplayName : FText::FromString(bHasStandard ? TEXT("Standard") : TEXT("None"));
}

TSharedRef<SWidget> SUplinkLoadout::MakePartPicture(UStaticMesh* Mesh)
{
	const TSharedRef<SBox> Box = SNew(SBox).WidthOverride(112.f).HeightOverride(56.f);
	if (Mesh)
	{
		const TSharedRef<FPartPicture> Part = PartPictures.Add_GetRef(MakeShared<FPartPicture>());
		Part->Mesh = Mesh;
		// Larger than on screen, for smooth edges
		Part->Target.Reset(NewObject<UTextureRenderTarget2D>());
		Part->Target->RenderTargetFormat = RTF_RGBA8_SRGB;
		Part->Target->ClearColor = FLinearColor::Black;
		Part->Target->InitAutoFormat(448, 224);
		Part->Brush.SetResourceObject(Part->Target.Get());
		Box->SetContent(SNew(SOpaqueImage).Image(&Part->Brush));
	}
	return Box;
}

TSharedRef<SWidget> SUplinkLoadout::MakeOption(const FUplinkWeaponPart* Option)
{
	const FName Id = Option ? Option->GetId() : NAME_None;
	const FUplinkWeaponPart* Shown = Option ? Option : Gun->Parts.FindByPredicate([this](const FUplinkWeaponPart& Part) { return Part.Mount == Mount; });
	return SNew(SCheckBox).Style(&UplinkStyle::Option())
		.IsChecked_Lambda([this, Option]() { return Find(Mount) == Option ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
		.OnCheckStateChanged_Lambda([this, Id](ECheckBoxState) { Choose(Id); })
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 12.f, 0.f)[MakePartPicture(Shown ? Shown->Mesh : nullptr)]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(GetPartName(Mount, Option)).Font(UplinkStyle::Bold(15))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Text(FText::FromString(Option ? Option->Describe() : TEXT("No changes")))
					.Font(UplinkStyle::Regular(12)).ColorAndOpacity(UplinkStyle::Dim).AutoWrapText(true)
				]
			]
		];
}

const FUplinkWeaponPart* SUplinkLoadout::Find(FName ForMount) const
{
	return Gun->Options.FindByPredicate([this, ForMount](const FUplinkWeaponPart& Option) { return Option.Mount == ForMount && Chosen.Contains(Option.GetId()); });
}

TSharedRef<SWidget> SUplinkLoadout::MakeStat(const TCHAR* Label, const TCHAR* Unit, TFunction<float(const FUplinkWeaponStats&)> Get, bool bMoreIsBetter)
{
	const auto Now = [this, Get]() { return Gun ? Get(Gun->GetStats(Chosen)) : 0.f; };
	const auto Next = [this, Get, Now]() { return Gun && Hovered ? Get(Gun->GetStats(With(*Hovered))) : Now(); };
	// The gun without changes fills half of the bar
	const auto Full = [this, Get]() { return Gun ? FMath::Max(2.f * Get(Gun->Stats), KINDA_SMALL_NUMBER) : 1.f; };
	const auto ChangeColour = [Now, Next, bMoreIsBetter]() -> FSlateColor
	{
		const float Change = Next() - Now();
		return FMath::IsNearlyZero(Change) ? UplinkStyle::Text : (Change > 0.f) == bMoreIsBetter ? UplinkStyle::Better : UplinkStyle::Bad;
	};
	const auto Write = [](float Value)
	{
		FNumberFormattingOptions Format;
		Format.MaximumFractionalDigits = Value < 10.f ? 2 : 0;
		return FText::AsNumber(Value, &Format).ToString();
	};
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(STextBlock).Text(FText::FromString(Label)).Font(UplinkStyle::Regular(13)).ColorAndOpacity(UplinkStyle::Dim)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(STextBlock).Font(UplinkStyle::Bold(13)).ColorAndOpacity_Lambda(ChangeColour).Text_Lambda([Now, Next, Write, Unit]()
				{
					const FString From = Write(Now()), To = Write(Next());
					return FText::FromString(From == To ? From + Unit : FString::Printf(TEXT("%s > %s%s"), *From, *To, Unit));
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
		[
			SNew(SBox).HeightOverride(5.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Now, Next, Full]() { return FMath::Min(Now(), Next()) / Full(); }))
				[
					SNew(SImage).Image(White).ColorAndOpacity(UplinkStyle::Text)
				]
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Now, Next, Full]() { return FMath::Abs(Now() - Next()) / Full(); }))
				[
					SNew(SImage).Image(White).ColorAndOpacity_Lambda(ChangeColour)
				]
				+ SHorizontalBox::Slot().FillWidth(TAttribute<float>::CreateLambda([Now, Next, Full]() { return FMath::Max(0.f, 1.f - FMath::Max(Now(), Next()) / Full()); }))
				[
					SNew(SImage).Image(White).ColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 0.08f))
				]
			]
		];
}

TArray<FName> SUplinkLoadout::With(FName Id) const
{
	TArray<FName> Result = Chosen;
	for (const FUplinkWeaponPart& Option : Gun->Options)
	{
		if (Option.Mount == Mount)
		{
			Result.Remove(Option.GetId());
		}
	}
	if (!Id.IsNone())
	{
		Result.Add(Id);
	}
	return Result;
}

void SUplinkLoadout::Choose(FName Id)
{
	Chosen = With(Id);
	if (Preview.IsValid())
	{
		Preview->Show(Gun, Chosen);
	}

	TArray<FString> Names;
	for (const FName Part : Chosen)
	{
		Names.Add(Part.ToString());
	}
	GConfig->SetArray(LoadoutSection, LoadoutKey, Names, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
	if (AUplinkPlayerController* Player = Cast<AUplinkPlayerController>(Owner.Get()))
	{
		Player->ServerSetParts(Chosen);
	}
}
