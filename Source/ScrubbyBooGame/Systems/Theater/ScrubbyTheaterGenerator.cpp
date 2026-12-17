#include "Systems/Theater/ScrubbyTheaterGenerator.h"
#include "Systems/Theater/TheaterLayout.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Net/UnrealNetwork.h"
#include "DrawDebugHelpers.h"
#include "Components/SpotLightComponent.h"


#include "Materials/MaterialInterface.h"

using namespace Theater;

AScrubbyTheaterGenerator::AScrubbyTheaterGenerator()
{
    bReplicates=true;
    bAlwaysRelevant=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Grid")));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Block=Cube.Object;
    for(const TCHAR* Label:{TEXT("Floors"),TEXT("Walls"),TEXT("Props"),TEXT("Accents")})
    {
        auto* Layer=CreateDefaultSubobject<UInstancedStaticMeshComponent>(Label);
        Layer->SetupAttachment(RootComponent);
        Layer->SetStaticMesh(Block);
        Layer->SetCollisionProfileName(TEXT("BlockAll"));
        Layer->SetIsReplicated(false);
        MeshGroups.Add(Layer);
    }
}

void AScrubbyTheaterGenerator::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AScrubbyTheaterGenerator,LayoutSeed);
}

int32 AScrubbyTheaterGenerator::ResolveSeed(int32 First) const
{
    for(int I=0;I<FMath::Clamp(Attempts,1,100);++I)
    {
        const int32 Seed=static_cast<int32>(static_cast<uint32>(First)+I);
        Layout Plan;
        if(Seed!=0&&Plan.Generate(Seed,ExtraLinkChance,MinPassageCells,MaxDeadEnds)) return Seed;
        UE_LOG(LogTemp,Warning,TEXT("Stage_1 rejected seed %d"),Seed);
    }
    Layout Fallback;
    return PreviewSeed!=0&&Fallback.Generate(PreviewSeed,ExtraLinkChance,MinPassageCells,MaxDeadEnds)?PreviewSeed:0;
}

void AScrubbyTheaterGenerator::PreInitializeComponents()
{
    Super::PreInitializeComponents();
    if(!GetWorld()->IsGameWorld()||!HasAuthority()) return;
    // A new PIE world can reuse both the job seed and the global random stream.
    const int32 Seed=FixedSeed?FixedSeed:static_cast<int32>(FGuid::NewGuid().A & 0x7fffffffu);
    LayoutSeed=ResolveSeed(Seed);
    OnRep_LayoutSeed();
}
void AScrubbyTheaterGenerator::OnRep_LayoutSeed()
{
    Build(LayoutSeed);
}
void AScrubbyTheaterGenerator::PreviewLayout()
{
    if(GetWorld()->IsGameWorld()) return;
    Modify();
    PreviewSeed=ResolveSeed(PreviewSeed);
    Build(PreviewSeed);
}
void AScrubbyTheaterGenerator::ValidateLayouts()
{
    TSet<int32> Unique;
    for(int I=1;I<=100;++I)
    {
        int32 Seed=ResolveSeed(I);
        Layout L;
        if(!Seed||!L.Generate(Seed,ExtraLinkChance,MinPassageCells,MaxDeadEnds))
        {
            UE_LOG(LogTemp,Error,TEXT("No valid layout for seed %d"),I);
            return;
        }
        Unique.Add(Seed);
    }
    UE_LOG(LogTemp,Display,TEXT("SB_VALIDATE 100/100, %d distinct seeds"),Unique.Num());
}

void AScrubbyTheaterGenerator::Build(int32 Seed)
{
    Layout L;
    if(!Seed||!L.Generate(Seed,ExtraLinkChance,MinPassageCells,MaxDeadEnds))
    {
        UE_LOG(LogTemp,Error,TEXT("Stage_1 invalid seed %d"),Seed);
        return;
    }
    Anchors.Reset();
    TArray<FTransform> Parts[5];
    struct Window { P Cell, Side; };
    TArray<Window> Windows;
    // Only open walls on vacant tiles, with enough setback for an exterior light.
    for(int Y=0;Y<H;++Y)
    for(int X=0;X<W;++X)
    {
        P Cell(X,Y);
        if(L.At(Cell)!=1) continue;
        if(Windows.ContainsByPredicate([&](Window Other){return (Cell-Other.Cell).SizeSquared()<9;})) continue;
        for(P D:Directions)
        {
            P Outside=Cell+D;
            if(L.At(Outside)>0||(Outside.Y<0&&Outside.X>=16&&Outside.X<=21)) continue;
            Windows.Add(Window{Cell,D});
            break;
        }
    }
    auto Box=[&](int Layer,double X,double Y,double Z,double Width,double Depth,double Height)
    {
        Parts[Layer].Emplace(FQuat::Identity,FVector(Y,X,Z),FVector(Depth,Width,Height)*.01);
    };
    for(int Y=0;Y<H;++Y)
    for(int X=0;X<W;++X)
    {
        P Cell(X,Y);
        int Id=L.At(Cell);
        if(Id!=1&&Id<4) continue;
        double A=X*200+100,B=Y*200+100;
        Box(0,A,B,-10,200,200,20);
        Box(1,A,B,365,200,200,10);
        for(P D:Directions)
        {
            P Next=Cell+D;
            int Other=L.At(Next);
            if(Other==Id||Other==2||Other==3||(Id==1&&Other>=4)) continue;
            double U=A+D.X*96,V=B+D.Y*96;
            bool Vertical=D.X!=0;
            if(L.IsDoor(Cell,Next))
            {
                Box(1,U,V,295,Vertical?8:200,Vertical?200:8,130);
                for(int S:{-1,1})
                    Box(2,U+(Vertical?0:S*85),V+(Vertical?S*85:0),115,Vertical?12:30,Vertical?30:12,230);
            }
            else if(Id==1&&Windows.ContainsByPredicate([&](Window Pane){return Pane.Cell==Cell&&Pane.Side==D;}))
            {
                auto Panel=[&](int Material,double Offset,double Z,double Width,double Height,double Depth)
                {
                    Box(Material,U+(Vertical?0:Offset),V+(Vertical?Offset:0),Z,
                        Vertical?Depth:Width,Vertical?Width:Depth,Height);
                };
                Panel(1,0,58,200,116,8);
                Panel(1,0,322,200,76,8);
                for(int Sign:{-1,1})
                {
                    Panel(1,Sign*85,200,30,168,8);
                    Panel(2,Sign*67,200,6,168,12);
                    Panel(2,Sign*23,200,4,158,9);
                }
                Panel(2,0,119,142,6,14);
                Panel(2,0,281,142,6,12);
                Panel(2,0,229,136,5,10);
                Panel(4,0,200,134,162,1);
            }
            else Box(1,U,V,180,Vertical?8:200,Vertical?200:8,360);
        }
    }
    // A 200 cm tile has 184 cm clear between walls. Keep all props
    // within one 48 cm strip and leave junctions and thresholds free.
    FRandomStream Decor(Seed);
    int Props=0;
    for(int Y=0;Y<H;++Y)
    for(int X=0;X<W;++X)
    {
        P Cell(X,Y);
        if(L.At(Cell)!=1) continue;
        TArray<P> Neighbors,Walls;
        bool Threshold=false;
        for(P D:Directions)
        {
            if(L.At(Cell+D)==1) Neighbors.Add(D);
            else if(L.IsDoor(Cell+D,Cell)) Threshold=true;
            else Walls.Add(D);
        }
        if((Y==17&&(X==16||X==21))||Threshold||Neighbors.Num()>2||Walls.IsEmpty()||Neighbors.IsEmpty()) continue;
        const bool End=Neighbors.Num()==1;
        const bool Corner=!End&&Neighbors[0]+Neighbors[1]!=P::ZeroValue;
        const bool Long=!End&&!Corner&&(L.At(Cell+Neighbors[0]*2)==1||L.At(Cell+Neighbors[1]*2)==1);
        P Side=End?P(-Neighbors[0].X,-Neighbors[0].Y):Walls[0];
        if(!End&&!Corner&&Decor.FRand()>.44f) continue;
        const double U=X*200+100+Side.X*68,V=Y*200+100+Side.Y*68;
        auto Piece=[&](int Layer,double Along,double Z,double Len,double Depth,double Height)
        {
            Box(Layer,U+Side.Y*Along,V+Side.X*Along,Z,Side.X?Depth:Len,Side.X?Len:Depth,Height);
        };
        if(End)
        {
            Piece(2,0,27,88,44,54);
            Piece(3,0,56,92,46,6);
        }
        else if(Corner)
        {
            Piece(2,0,24,38,38,48);
            for(int Z:{8,25,47}) Piece(3,0,Z,42,42,4);
        }
        else if(Long)
        {
            Piece(2,0,44,130,40,8);
            for(int Sign:{-1,1}) Piece(2,Sign*50,20,10,36,40);
        }
        else
        {
            Piece(2,0,70,54,28,140);
            Piece(3,0,100,44,30,28);
        }
        const FString Marker=FString::Printf(TEXT("09-%c_%s_%d"),TEXT('A')+Props%26,End?TEXT("Chest"):Corner?TEXT("Basket"):Long?TEXT("Bench"):TEXT("Cabinet"),Props+1);
        Anchors.Add(FName(*Marker),GetActorTransform().TransformPosition(FVector(V,U,0)));
        ++Props;
    }
    UE_LOG(LogTemp,Display,TEXT("SB_CORRIDOR_PROPS %d"),Props);
    static const TCHAR* Names[]={TEXT("Props"),TEXT("Puppet"),TEXT("Janitor"),TEXT("Dressing"),TEXT("Costume"),TEXT("Sound")};
    FRandomStream Content(Seed);
    for(int I=2;I<8;++I)
    {
        const Room& R=L.Rooms[I];
        const double X=R.X*200,Y=R.Y*200;
        double A=X+R.Width*100,B=Y+R.Depth*100;
        auto Point=[&](const TCHAR* Kind,double U,double V,double Z)
        {
            FString Name=FString(Names[I-2])+TEXT("_")+Kind;
            Anchors.Add(FName(*Name),GetActorTransform().TransformPosition(FVector(V,U,Z)));
        };
        Point(TEXT("Ghost"),A,I==4?B+72:B,100);
        Point(TEXT("Stain"),A+Content.FRandRange(-40,40),I==4?B+55:B-60,1);
        Point(TEXT("Trash"),A-70,B+65,12);
        Point(TEXT("Web"),X+28,Y+28,200);
        Point(TEXT("Collectible"),X+70,Y+52,104);
        auto Furnish=[&](double U,double V,double Z,double Width,double Depth,double Height,int Material=2)
        {
            Box(Material,X+U,Y+V,Z,Width,Depth,Height);
        };
        Furnish(70,52,48,110,72,96);
        auto Shelf=[&](int U,int V)
        {
            for(int Z:{10,90,170}) Furnish(U,V,Z,70,130,8);
            for(int Sign:{-1,1}) Furnish(U,V+Sign*61,90,70,8,180);
        };
        switch(I)
        {
        case 2:
            Shelf(52,235); Shelf(52,575);
            Furnish(535,165,94,80,260,188);
            for(int J=0;J<5;++J) Furnish(430+J*30,730,90,26,60,180,3);
            for(int U:{140,460}) Furnish(U,610,40,80,80,80);
            break;
        case 3:
            Furnish(300,555,94,420,65,12);
            for(int J=-2;J<=2;++J) Furnish(300+J*78,555,124,32,32,48,3);
            Shelf(52,300);
            Furnish(510,90,43,120,75,86);
            Furnish(525,180,23,48,48,46,3);
            break;
        case 4:
            for(int J:{0,1})
            {
                Furnish(55,180+J*95,84,65,72,18,0);
                Furnish(355+J*145,67,24,52,78,48,0);
                Furnish(355+J*145,34,59,52,34,65,0);
                Furnish(287+J*145,89,88,8,144,176,1);
            }
            Furnish(185,46,46,62,62,92);
            Furnish(190,342,41,82,76,82,0);
            break;
        case 5:
            Furnish(200,550,85,340,65,14);
            Furnish(200,578,150,330,7,106,0);
            for(int U:{90,200,310}) Furnish(U,458,25,42,42,50,3);
            Shelf(350,228);
            break;
        case 6:
            Furnish(265,60,164,196,10,10);
            for(int U:{175,355}) Furnish(U,60,80,8,8,160);
            for(int U:{210,245,280,315}) Furnish(U,60,110,28,58,100,3);
            Furnish(65,164,79,14,14,158);
            Furnish(65,164,120,53,32,76,3);
            break;
        case 7:
            Shelf(48,340);
            Furnish(265,62,45,210,92,90);
            for(int J=0;J<8;++J) Furnish(180+J*23,62,94,10,60,8,3);
            Furnish(285,162,27,50,50,54);
            break;
        }
    }
    for(int I=0;I<MeshGroups.Num();++I)
    {
        auto* Layer=MeshGroups[I].Get();
        if(!GetWorld()->IsGameWorld()) Layer->Modify();
        Layer->ClearInstances();
        if(Palette.IsValidIndex(I)&&Palette[I]) Layer->SetMaterial(0,Palette[I]);
        Layer->AddInstances(Parts[I],false,false,true);
    }
    auto* Glass=FindComponentByTag<UInstancedStaticMeshComponent>(TEXT("TheaterGlass"));
    if(!Glass)
    {
        Glass=NewObject<UInstancedStaticMeshComponent>(this);
        Glass->SetupAttachment(RootComponent);
        Glass->ComponentTags.Add(TEXT("TheaterGlass"));
        Glass->SetStaticMesh(Block);
        Glass->SetCastShadow(false);
        Glass->SetCollisionProfileName(TEXT("BlockAll"));
        AddInstanceComponent(Glass);
        Glass->RegisterComponent();
    }
    Glass->ClearInstances();
    if(Palette.IsValidIndex(4)) Glass->SetMaterial(0,Palette[4]);
    Glass->AddInstances(Parts[4],false,false,true);
    TArray<UPointLightComponent*> OldLights;
    GetComponents(OldLights);
    for(auto* Light:OldLights)
        if(Light->ComponentHasTag(TEXT("GeneratedLamp")))
        {
            RemoveInstanceComponent(Light);
            Light->DestroyComponent();
        }
    for(Window Pane:Windows)
    {
        const FVector Outward(Pane.Side.Y,Pane.Side.X,0);
        const FVector Center(Pane.Cell.Y*200+100,Pane.Cell.X*200+100,0);
        auto* Moon=NewObject<USpotLightComponent>(this);
        Moon->ComponentTags.Add(TEXT("GeneratedLamp"));
        Moon->SetupAttachment(RootComponent);
        Moon->SetMobility(EComponentMobility::Movable);
        Moon->SetRelativeLocation(Center+Outward*218+FVector(0,0,327));
        Moon->SetRelativeRotation((-Outward+FVector(0,0,-.92)).Rotation());
        Moon->SetIntensityUnits(ELightUnits::Candelas);
        Moon->SetIntensity(820);
        Moon->SetLightColor(FLinearColor(.36f,.64f,1.f));
        Moon->SetInnerConeAngle(21);
        Moon->SetOuterConeAngle(36);
        Moon->SetAttenuationRadius(620);
        Moon->SetSourceRadius(4);
        Moon->SetCastShadows(true);
        Moon->MaxDrawDistance=1850;
        Moon->MaxDistanceFadeRange=450;
        AddInstanceComponent(Moon);
        Moon->RegisterComponent();
    }
    UE_LOG(LogTemp,Display,TEXT("SB_WINDOWS %d"),Windows.Num());
    auto Lamp=[&](double X,double Y,float Power)
    {
        auto* Light=NewObject<UPointLightComponent>(this);
        Light->ComponentTags.Add(TEXT("GeneratedLamp"));
        Light->SetupAttachment(RootComponent);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(FVector(Y,X,290));
        Light->SetLightColor(FLinearColor(.52f,.72f,1.f));
        Light->SetIntensityUnits(ELightUnits::Candelas);
        Light->SetIntensity(Power);
        AddInstanceComponent(Light);
        Light->SetAttenuationRadius(520);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
    };
    for(int I=2;I<8;++I)
    {
        const auto C=L.Rooms[I].Center();
        Lamp(C.X*200,C.Y*200,210);
    }
    TArray<P> Lit;
    for(int Y=0;Y<H;++Y)
    for(int X=0;X<W;++X)
    {
        const P C(X,Y);
        if(L.At(C)!=1) continue;
        if(!Lit.ContainsByPredicate([&](P A){return (C-A).SizeSquared()<5;}))
        {
            Lit.Add(C);
            Lamp(X*200+100,Y*200+100,95);
        }
    }
    if(bDebugLayout)
    {
        auto Draw=[&](const TArray<Link>& Edges,FColor Color,float Height)
        {
            auto WorldPoint=[&](int Index)
            {
                auto C=L.Rooms[Index].Center();
                return GetActorTransform().TransformPosition(FVector(C.Y*200,C.X*200,Height));
            };
            for(auto E:Edges) DrawDebugLine(GetWorld(),WorldPoint(E.A),WorldPoint(E.B),Color,false,30,0,9);
        };
        Draw(L.Graph,FColor::Cyan,1300);
        Draw(L.Tree,FColor::Orange,1320);
    }
    UE_LOG(LogTemp,Display,TEXT("SB_LAYOUT seed=%d cells=%d ends=%d anchors=%d"),Seed,L.Length,L.Ends,Anchors.Num());
    OnTheaterBuilt.Broadcast(Seed);
}







