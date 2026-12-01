#pragma once

struct FBox
{
	FVector Min;
	FVector Max;

	FBox() = default;

	FBox(const FVector& InMin, const FVector& InMax)
	    : Min(InMin), Max(InMax)
	{
	}

	// UE FBox(ForceInit) 대응: 아무 점도 포함하지 않는 빈 박스 (Min = +FLT_MAX, Max = -FLT_MAX)
	// 이후 += 로 점/박스를 누적하면 첫 입력이 그대로 Min/Max가 된다.
	explicit FBox(int32 /*Init*/)
	    : Min(FVector(FLT_MAX)), Max(FVector(-FLT_MAX))
	{
	}

	bool IsValid() const
	{
		return Min.X <= Max.X && Min.Y <= Max.Y && Min.Z <= Max.Z;
	}

	FBox& operator+=(const FVector& Point)
	{
		Min.X = std::min(Min.X, Point.X);
		Min.Y = std::min(Min.Y, Point.Y);
		Min.Z = std::min(Min.Z, Point.Z);

		Max.X = std::max(Max.X, Point.X);
		Max.Y = std::max(Max.Y, Point.Y);
		Max.Z = std::max(Max.Z, Point.Z);
		return *this;
	}

	FBox& operator+=(const FBox& Other)
	{
		Expand(Other);
		return *this;
	}

	FBox GetWorldAABB(const FMatrix& M) const
	{
		FVectorRegister Minreg = VectorSIMD::LoadFloat3(&Min.X);
		FVectorRegister Maxreg = VectorSIMD::LoadFloat3(&Max.X);
		FVectorRegister Centerreg = VectorSIMD::Mul(VectorSIMD::Add(Minreg, Maxreg), VectorSIMD::SetVal(0.5f));
		FVectorRegister Extentreg = VectorSIMD::Mul(VectorSIMD::Sub(Maxreg, Minreg), VectorSIMD::SetVal(0.5f));

		// 중심은 그냥 변환
		float center[4];
		VectorSIMD::Store(center, Centerreg);
		FVector4 C = FVector4(center[0], center[1], center[2], 1.0f) * M;

		// 범위는 회전 부분의 절댓값으로 변환
		FVectorRegister Ereg = VectorSIMD::Add(
		    VectorSIMD::Add(
		        VectorSIMD::Mul(VectorSIMD::SplatX(Extentreg), VectorSIMD::Abs(VectorSIMD::Load(M.M[0]))),
		        VectorSIMD::Mul(VectorSIMD::SplatY(Extentreg), VectorSIMD::Abs(VectorSIMD::Load(M.M[1])))),
		    VectorSIMD::Mul(VectorSIMD::SplatZ(Extentreg), VectorSIMD::Abs(VectorSIMD::Load(M.M[2]))));

		FVector E;
		VectorSIMD::StoreFloat3(&E.X, Ereg);

		return FBox{FVector(C.X, C.Y, C.Z) - E, FVector(C.X, C.Y, C.Z) + E};
	}

	void Expand(const FBox& Other)
	{
		Min.X = std::min(Min.X, Other.Min.X);
		Min.Y = std::min(Min.Y, Other.Min.Y);
		Min.Z = std::min(Min.Z, Other.Min.Z);

		Max.X = std::max(Max.X, Other.Max.X);
		Max.Y = std::max(Max.Y, Other.Max.Y);
		Max.Z = std::max(Max.Z, Other.Max.Z);
	}

	void Expand(const FVector& Point)
	{
		Min.X = std::min(Min.X, Point.X);
		Min.Y = std::min(Min.Y, Point.Y);
		Min.Z = std::min(Min.Z, Point.Z);

		Max.X = std::max(Max.X, Point.X);
		Max.Y = std::max(Max.Y, Point.Y);
		Max.Z = std::max(Max.Z, Point.Z);
	}

	FVector GetCenter() const
	{
		return (Max + Min) * 0.5f;
	}

	FVector GetHalfExtent() const
	{
		return (Max - Min) * 0.5f;
	}

	inline FVector GetClosestPointTo(const FVector& Point) const
	{
		return FVector(
		    FMath ::Clamp(Point.X, Min.X, Max.X),
		    FMath ::Clamp(Point.Y, Min.Y, Max.Y),
		    FMath ::Clamp(Point.Z, Min.Z, Max.Z)
		);
	}

	inline bool IsInside(const FVector& Point) const
	{
		return (Point.X >= Min.X && Point.X <= Max.X) &&
		       (Point.Y >= Min.Y && Point.Y <= Max.Y) &&
		       (Point.Z >= Min.Z && Point.Z <= Max.Z);
	}
};
