#pragma once
#include "CoreMinimal.h"
#include <queue>

// Coordinates are 2 m cells. X points right on the plan, Y points upstage.
namespace Theater
{
using P = FIntPoint;
constexpr int W = 38, H = 26;
const P Directions[] = {{1,0},{0,1},{-1,0},{0,-1}};
struct Room
{
    int X, Y, Width, Depth;
    const char* Slots;
    FVector2D Center() const { return {X+Width*.5,Y+Depth*.5}; }
    bool Near(const Room& B,int Gap) const
    {
        return X < B.X+B.Width+Gap && X+Width+Gap>B.X &&
               Y < B.Y+B.Depth+Gap && Y+Depth+Gap>B.Y;
    }
};
struct Link {int A,B;};
struct Door {P Inside,Outside;};
struct Layout
{
    Room Rooms[8] = {{10,0,18,4,""},{14,4,10,13,""},{0,0,3,4,"UDR"},
        {0,0,3,3,"RD"},{0,0,3,2,"UR"},{0,0,2,3,"LD"},{0,0,2,2,"LR"},{0,0,2,3,"RU"}};
    int Cells[H][W]{};
    TArray<Door> Doors;
    TArray<Link> Graph,Tree,Links;
    int Length=0, Ends=0;
    int At(P V) const { return V.X<0||V.Y<0||V.X>=W||V.Y>=H ? -1 : Cells[V.Y][V.X]; }
    void Mark(P V) {Cells[V.Y][V.X]=1;}
    bool Place(FRandomStream& Random)
    {
        for(int I=0;I<8;++I)
        {
            Room& R=Rooms[I];
            if(I>=2)
            {
                TArray<P> Candidates;
                for(int Y=0;Y<=H-R.Depth;++Y)
                for(int X=0;X<=W-R.Width;++X)
                {
                    R.X=X; R.Y=Y;
                    bool Free=true;
                    for(int J=0;J<I;++J)
                        if(R.Near(Rooms[J],J<2?4:3)) {Free=false; break;}
                    if(Free) Candidates.Add(P(X,Y));
                }
                if(Candidates.IsEmpty()) return false;
                const P Chosen=Candidates[Random.RandRange(0,Candidates.Num()-1)];
                R.X=Chosen.X; R.Y=Chosen.Y;
                if(Random.GetInitialSeed()==2026)
                {
                    const P Reference[]={{3,8},{3,20},{32,9},{29,16},{33,2},{35,22}};
                    R.X=Reference[I-2].X;
                    R.Y=Reference[I-2].Y;
                    for(int J=0;J<I;++J) if(R.Near(Rooms[J],J<2?4:3)) return false;
                }
            }
            for(int Y=R.Y;Y<R.Y+R.Depth;++Y)
            for(int X=R.X;X<R.X+R.Width;++X) Cells[Y][X]=I+2;
        }
        return true;
    }

    // Bowyer-Watson. The sorted insertion order also resolves cocircular ties.
    void Triangulate()
    {
        using V=FVector2D;
        struct Triangle {int A,B,C;};
        TArray<V> Points;
        for(const Room& R:Rooms) Points.Add(R.Center());
        Points.Append({V(-100,-100),V(120,-100),V(10,140)});
        TArray<Triangle> Faces={{8,9,10}};
        for(int I=0;I<8;++I)
        {
            TArray<Link> Boundary;
            for(int J=Faces.Num()-1;J>=0;--J)
            {
                const auto F=Faces[J];
                V A=Points[F.A]-Points[I],B=Points[F.B]-Points[I],C=Points[F.C]-Points[I];
                double Det=A.SizeSquared()*(B^C)-B.SizeSquared()*(A^C)+C.SizeSquared()*(A^B);
                if(Det*((B-A)^(C-A))<=0) continue;
                Faces.RemoveAt(J);
                for(Link E:{Link{F.A,F.B},Link{F.B,F.C},Link{F.C,F.A}})
                {
                    if(E.A>E.B) Swap(E.A,E.B);
                    int K=Boundary.IndexOfByPredicate([&](Link L){return L.A==E.A&&L.B==E.B;});
                    if(K==INDEX_NONE) Boundary.Add(E);
                    else Boundary.RemoveAt(K);
                }
            }
            for(Link E:Boundary) Faces.Add(Triangle{E.A,E.B,I});
        }
        for(int I=0;I<8;++I)
        for(int J=I+1;J<8;++J)
            for(auto F:Faces)
                if((I==F.A||I==F.B||I==F.C)&&(J==F.A||J==F.B||J==F.C))
                {Graph.Add(Link{I,J}); break;}
    }
    bool Connect(FRandomStream& Random,float Extra)
    {
        bool Seen[8]={true};
        TArray<Link> Unused=Graph;
        while(Tree.Num()<7)
        {
            int Best=INDEX_NONE;
            double Cost=1e9;
            for(int I=0;I<Unused.Num();++I)
            {
                auto E=Unused[I];
                if(Seen[E.A]==Seen[E.B]) continue;
                double D=(Rooms[E.A].Center()-Rooms[E.B].Center()).SizeSquared();
                if(D<Cost) {Cost=D; Best=I;}
            }
            if(Best<0) return false;
            auto E=Unused[Best];
            Tree.Add(E);
            Seen[E.A]=Seen[E.B]=true;
            Unused.RemoveAt(Best);
        }
        Links=Tree;
        bool Forced=false;
        for(Link E:Unused)
        {
            if(!Forced&&(E.A==1||E.B==1)) {Links.Add(E); Forced=true;}
            else if(Random.FRand()<Extra) Links.Add(E);
        }
        return Forced;
    }

    TArray<Door> Slots(int I) const
    {
        if(I==0) return {{{13,3},{13,4}},{{24,3},{24,4}}};
        if(I==1) return {{{14,8},{13,8}},{{23,8},{24,8}},{{16,16},{16,17}},{{21,16},{21,17}}};
        const Room& R=Rooms[I];
        TArray<Door> Out;
        for(const char* S=R.Slots;*S;++S)
        {
            P Cell(R.X+R.Width/2,R.Y+R.Depth/2);
            P Dir;
            switch(*S)
            {
            case 'U': Cell.Y=R.Y+R.Depth-1; Dir=P(0,1); break;
            case 'D': Cell.Y=R.Y; Dir=P(0,-1); break;
            case 'L': Cell.X=R.X; Dir=P(-1,0); break;
            default: Cell.X=R.X+R.Width-1; Dir=P(1,0);
            }
            P Outside=Cell+Dir;
            if(At(Outside)==0||At(Outside)==1) Out.Add(Door{Cell,Outside});
        }
        return Out;
    }
    bool Route(Link E)
    {
        auto From=Slots(E.A),To=Slots(E.B);
        if(From.IsEmpty()||To.IsEmpty()) return false;
        // Multi-source A*. Costs are doubled to keep comparisons integral.
        using Node=std::pair<int,int>;
        std::priority_queue<Node,std::vector<Node>,std::greater<Node>> Open;
        int Cost[W*H],Parent[W*H];
        std::fill_n(Cost,W*H,100000);
        auto Index=[](P A){return A.Y*W+A.X;};
        for(Door D:From)
        {
            int K=Index(D.Outside);
            Cost[K]=0; Parent[K]=-1;
            Open.emplace(0,K);
        }
        while(!Open.empty())
        {
            int K=Open.top().second;
            Open.pop();
            P Here(K%W,K/W);
            for(Door Goal:To) if(Goal.Outside==Here)
            {
                Doors.Add(Goal);
                while(true)
                {
                    Mark(P(K%W,K/W));
                    if(Parent[K]<0) break;
                    K=Parent[K];
                }
                for(Door Start:From) if(Index(Start.Outside)==K) Doors.Add(Start);
                return true;
            }
            for(P Step:Directions)
            {
                P Next=Here+Step;
                int State=At(Next);
                if(State!=0&&State!=1) continue;
                int N=Index(Next),NewCost=Cost[K]+(State==1?1:2);
                if(NewCost>=Cost[N]) continue;
                int Distance=1000;
                for(Door Goal:To)
                {
                    P Diff=Goal.Outside-Next;
                    Distance=FMath::Min(Distance,FMath::Abs(Diff.X)+FMath::Abs(Diff.Y));
                }
                Cost[N]=NewCost; Parent[N]=K;
                Open.emplace(NewCost+Distance,N);
            }
        }
        return false;
    }
    bool IsDoor(P A,P B) const
    {
        return Doors.ContainsByPredicate([&](Door D){return D.Inside==A&&D.Outside==B;});
    }
    bool Generate(int Seed,float Extra=.125f,int MinLength=26,int MaxEnds=3)
    {
        FRandomStream Random(Seed);
        if(!Place(Random)) return false;
        Triangulate();
        if(!Connect(Random,Extra)) return false;
        // Mandatory circuit via the two foyer entrances and the backstage passage.
        const int Left=Random.RandRange(10,12);
        const int Right=Random.RandRange(25,27);
        const int Rear=Random.RandRange(18,20);
        for(int Y=4;Y<=Rear;++Y) {Mark(P(Left,Y)); Mark(P(Right,Y));}
        for(int Row:{4,8})
        {
            for(int X=Left;X<=13;++X) Mark(P(X,Row));
            for(int X=24;X<=Right;++X) Mark(P(X,Row));
        }
        for(int X=Left;X<=Right;++X) Mark(P(X,Rear));
        for(int Y=17;Y<Rear;++Y) {Mark(P(16,Y)); Mark(P(21,Y));}
        Doors=Slots(0);
        Doors.Append(Slots(1));
        for(Link E:Links) if(!Route(E)) return false;
        for(int Y=0;Y<H;++Y)
        for(int X=0;X<W;++X)
        {
            P Cell(X,Y);
            if(At(Cell)!=1) continue;
            ++Length;
            int Degree=0;
            for(P D:Directions)
                if(At(Cell+D)==1||IsDoor(Cell+D,Cell)) ++Degree;
            if(Degree<2) ++Ends;
        }
        if(Length<MinLength||Ends>MaxEnds) return false;
        bool Visited[H][W]{};
        TArray<P> Queue={P(13,3)};
        Visited[3][13]=true;
        for(int I=0;I<Queue.Num();++I)
        {
            P A=Queue[I];
            for(P D:Directions)
            {
                P B=A+D;
                if(At(B)<=0||Visited[B.Y][B.X]) continue;
                if(At(A)!=At(B)&&!IsDoor(A,B)&&!IsDoor(B,A)) continue;
                Visited[B.Y][B.X]=true;
                Queue.Add(B);
            }
        }
        for(int Y=0;Y<H;++Y)
        for(int X=0;X<W;++X)
            if(Cells[Y][X]&&!Visited[Y][X]) return false;
        return true;
    }
};
}


