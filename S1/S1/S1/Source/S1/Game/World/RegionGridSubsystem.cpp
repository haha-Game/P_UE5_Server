#include "Game/World/RegionGridSubsystem.h"
#include "RegionGrid.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include <limits>
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/Engine.h"
#include "Engine/TextRenderActor.h"
#include "Components/TextRenderComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

static TAutoConsoleVariable<int32> CVarRegionGrid(TEXT("s1.RegionGrid"), 1,
												  TEXT("Show logical server region boundaries (0/1)."));

bool URegionGridSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::Editor || Type == EWorldType::PIE || Type == EWorldType::Game;
}

float URegionGridSubsystem::GroundHeight(float X, float Y) const
{
	const FVector Start(X, Y, 20000), End(X, Y, -10000);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RegionGridHeight), true);
	float Height = -FLT_MAX;
	// Query components directly too: editor worlds may not expose a physics scene trace.
	for (const auto& Weak : GroundMeshes)
		if (auto* Mesh = Weak.Get())
		{
			const FBox Box = Mesh->Bounds.GetBox();
			if (X < Box.Min.X || X > Box.Max.X || Y < Box.Min.Y || Y > Box.Max.Y)
				continue;
			if (Mesh->LineTraceComponent(Hit, Start, End, Query))
				Height = FMath::Max(Height, float(Hit.ImpactPoint.Z));
		}
	return Height > -FLT_MAX ? Height + 2.f : std::numeric_limits<float>::quiet_NaN();
}

void URegionGridSubsystem::BuildGrid()
{
	using namespace RegionGrid;
	GroundMeshes.Reset();
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UStaticMeshComponent*> Components;
		It->GetComponents(Components);
		for (auto* Mesh : Components)
		{
			// Trace only the authored sand terrain, never rocks, buildings or props.
			UStaticMesh* Asset = Mesh->GetStaticMesh();
			if (Asset && Asset->GetPathName().StartsWith(TEXT("/Game/Asset/DesertPack/OpenField/Terrain/SM_Dune_")))
				GroundMeshes.Add(Mesh);
		}
	}
	auto AddBoundary = [this](float X1, float Y1, float X2, float Y2)
	{
		const int Steps = FMath::CeilToInt(FVector2D(X2 - X1, Y2 - Y1).Size() / 100.f);
		FVector Previous(X1, Y1, GroundHeight(X1, Y1));
		for (int i = 1; i <= Steps; ++i)
		{
			const float T = float(i) / Steps, X = FMath::Lerp(X1, X2, T), Y = FMath::Lerp(Y1, Y2, T);
			const FVector Next(X, Y, GroundHeight(X, Y));
			if (FMath::IsFinite(Previous.Z) && FMath::IsFinite(Next.Z))
				Lines.Add({Previous, Next});
			Previous = Next;
		}
	};
	for (int i = 0; i <= Columns; ++i)
		AddBoundary(XEdges[i], MinY, XEdges[i], MaxY);
	for (int i = 0; i <= Rows; ++i)
		if (i != 1)
			AddBoundary(MinX, YEdges[i], MaxX, YEdges[i]);
	FActorSpawnParameters GridParams;
	GridParams.ObjectFlags |= RF_Transient;
	GridActor = GetWorld()->SpawnActor<AActor>(FVector::ZeroVector, FRotator::ZeroRotator, GridParams);
	if (GridActor)
	{
		auto* Mesh = NewObject<UInstancedStaticMeshComponent>(GridActor, TEXT("RegionBoundaryLines"), RF_Transient);
		GridActor->SetRootComponent(Mesh);
		GridActor->AddInstanceComponent(Mesh);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		auto* Material = UMaterialInstanceDynamic::Create(
			LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")),
			Mesh);
		Material->SetVectorParameterValue(TEXT("Color"), FLinearColor(0, .8f, 1.f));
		Mesh->SetMaterial(0, Material);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->RegisterComponent();
		for (const auto& Line : Lines)
		{
			const FVector Delta = Line.Value - Line.Key;
			Mesh->AddInstance(FTransform(Delta.Rotation(), (Line.Key + Line.Value) * .5f,
										 FVector((Delta.Size() + 1.f) / 100.f, .6f, .02f)),
							  true);
		}
	}
	// Keep labels out of prop footprints, including enough clearance for the text width.
	TArray<FBox> Obstacles;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		TInlineComponentArray<UStaticMeshComponent*> Components;
		It->GetComponents(Components);
		for (auto* Mesh : Components)
		{
			UStaticMesh* Asset = Mesh->GetStaticMesh();
			if (!Asset || Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision ||
				Asset->GetPathName().StartsWith(TEXT("/Game/Asset/DesertPack/OpenField/Terrain/SM_Dune_")))
				continue;
			Obstacles.Add(Mesh->Bounds.GetBox());
		}
	}
	for (int i = 0; i < Count; ++i)
	{
		if (!IsActive(i))
			continue;
		const int Column = i % Columns, Row = i / Columns;
		const float CenterPX = CenterX(Column), CenterPY = CenterY(Row);
		const float LowY = YEdges[Row], HighY = YEdges[Row == 0 ? 2 : Row + 1];
		FVector LabelPosition = FVector::ZeroVector;
		float BestScore = FLT_MAX;
		for (int U = 0; U <= 10; ++U)
			for (int V = 0; V <= 10; ++V)
			{
				const float X = FMath::Lerp(XEdges[Column] + 1800.f, XEdges[Column + 1] - 1800.f, U / 10.f);
				const float Y = FMath::Lerp(LowY + 1800.f, HighY - 1800.f, V / 10.f);
				const float GroundZ = GroundHeight(X, Y);
				if (!FMath::IsFinite(GroundZ))
					continue;
				float ObstacleTop = GroundZ;
				bool Blocked = false;
				for (const auto& Box : Obstacles)
				{
					if (X < Box.Min.X - 1800.f || X > Box.Max.X + 1800.f || Y < Box.Min.Y - 1800.f ||
						Y > Box.Max.Y + 1800.f || Box.Max.Z < GroundZ + 100.f)
						continue;
					Blocked = true;
					ObstacleTop = FMath::Max(ObstacleTop, float(Box.Max.Z));
				}
				const float Score = FMath::Square(X - CenterPX) + FMath::Square(Y - CenterPY) +
									(Blocked ? 1.e10f + FMath::Square(ObstacleTop - GroundZ) : 0.f);
				if (Score < BestScore)
				{
					BestScore = Score;
					LabelPosition =
						FVector(X, Y, (Blocked ? ObstacleTop : GroundZ) + (GetWorld()->IsGameWorld() ? 550.f : 1000.f));
				}
			}
		if (BestScore == FLT_MAX)
			continue;
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Label = GetWorld()->SpawnActor<ATextRenderActor>(LabelPosition, FRotator(0, 0, 0), Params);
		if (!Label)
			continue;
		auto* Text = Label->GetTextRender();
		Text->SetText(FText::FromString(FString::Printf(TEXT("Z%02d\nWorkers %d"), i + 1, WorkerCount(i))));
		Text->SetWorldSize(GetWorld()->IsGameWorld() ? 150.f : 400.f);
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetTextRenderColor(FColor::Cyan);
		Text->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Labels.Add(Label);
	}
}

void URegionGridSubsystem::Tick(float DeltaTime)
{
	auto* World = GetWorld();
	if (!World || !World->GetMapName().Contains(TEXT("L_DesertOpenField")))
		return;
	const bool Show = CVarRegionGrid.GetValueOnGameThread() != 0;
	if (Show && !IsValid(GridActor))
	{
		BuildDelay += DeltaTime;
		if (BuildDelay < 2.f)
			return;
		BuildGrid();
	}
	for (const auto& Label : Labels)
		if (IsValid(Label))
		{
			Label->SetActorHiddenInGame(!Show);
			if (Show && !World->ViewLocationsRenderedLastFrame.IsEmpty())
				Label->SetActorRotation(
					(World->ViewLocationsRenderedLastFrame[0] - Label->GetActorLocation()).Rotation());
#if WITH_EDITOR
			if (!World->IsGameWorld())
				Label->SetIsTemporarilyHiddenInEditor(!Show);
#endif
		}
	if (IsValid(GridActor))
	{
		GridActor->SetActorHiddenInGame(!Show);
#if WITH_EDITOR
		if (!World->IsGameWorld())
			GridActor->SetIsTemporarilyHiddenInEditor(!Show);
#endif
	}
	if (!Show)
		return;

	if (World->IsGameWorld())
		if (auto* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
		{
			const FVector P = Pawn->GetActorLocation();
			if (P.X < 90000 && GEngine)
				GEngine->AddOnScreenDebugMessage(
					0x53475244, 0.f, FColor::Cyan,
					FString::Printf(TEXT("Server Grid 12 zones | Zone Z%02d | Dedicated region lanes"),
									RegionGrid::Index(P.X, P.Y) + 1));
		}
}

void URegionGridSubsystem::Deinitialize()
{
	for (const auto& Label : Labels)
		if (IsValid(Label))
			Label->Destroy();
	if (IsValid(GridActor))
		GridActor->Destroy();
	Labels.Empty();
	Lines.Empty();
	Super::Deinitialize();
}
