#include "UI/PixelCursor.h"

#include "Framework/Application/SlateApplication.h"

namespace
{
	// Цвета знака — как на экране (курсор рисует система, а не движок).
	const FColor Light(0xF1, 0xEF, 0xE6);
	const FColor Dark(0x05, 0x08, 0x06);
	const FColor Red(0xFF, 0x5F, 0x3A);
	const FColor Amber(0xFF, 0xB6, 0x48);

	// Точка знака — столько точек экрана при кадре высотой DesignHeight; на крупном кадре — пропорционально больше.
	const int32 BasePixels = 2;
	const float DesignHeight = 720.f;

	// Знак — строки точек: '#' — светлое, 'o' — тёмная деталь, '.' — пусто. Тёмную кайму в одну точку вокруг знака
	// строит код. Hot — точка, которой знак указывает, в его точках от левого верхнего угла.
	struct FGlyph
	{
		TArray<FString> Rows;
		FVector2f Hot = FVector2f::ZeroVector;
		FColor Fill = Light;
	};

	// Знак, повёрнутый на четверть оборота по часовой стрелке: так шеврон «вправо» становится шевроном «вниз».
	FGlyph Turn(const FGlyph& Glyph)
	{
		const int32 Height = Glyph.Rows.Num();
		const int32 Width = Glyph.Rows[0].Len();
		FGlyph Turned;
		Turned.Fill = Glyph.Fill;
		Turned.Hot = FVector2f(Height - Glyph.Hot.Y, Glyph.Hot.X);
		for (int32 Row = 0; Row < Width; ++Row)
		{
			FString Line;
			for (int32 Column = 0; Column < Height; ++Column)
			{
				Line.AppendChar(Glyph.Rows[Height - 1 - Column][Row]);
			}
			Turned.Rows.Add(Line);
		}
		return Turned;
	}

	FGlyph GetGlyph(ECursorKind Kind)
	{
		switch (Kind)
		{
		case ECursorKind::Hand:
			return { { TEXT("...##......"), TEXT("...##......"), TEXT("...##......"), TEXT("...##......"), TEXT("...##.##..."), TEXT("...##o##o##"), TEXT("##.##o##o##"),
				TEXT("###########"), TEXT(".##########"), TEXT(".##########"), TEXT("..#########"), TEXT("..########."), TEXT("...#######.") }, FVector2f(3.5f, 0) };
		case ECursorKind::Palm:
			return { { TEXT("....##......"), TEXT(".##o##o##..."), TEXT(".##o##o##o##"), TEXT(".##o##o##o##"), TEXT(".##o##o##o##"), TEXT(".###########"), TEXT("#o##########"),
				TEXT("##o#########"), TEXT("############"), TEXT(".###########"), TEXT(".##########."), TEXT("..#########."), TEXT("...#######..") }, FVector2f(6, 6) };
		case ECursorKind::Grab:
			return { { TEXT(".##o##o##o#."), TEXT("###o##o##o##"), TEXT("###o##o##o##"), TEXT("#o##########"), TEXT("##o#########"), TEXT("############"), TEXT(".###########"),
				TEXT(".##########."), TEXT("..#########."), TEXT("...#######..") }, FVector2f(6, 5) };
		case ECursorKind::Approach:
			return { { TEXT("###.......###"), TEXT("#...........#"), TEXT("#...........#"), TEXT("............."), TEXT("......#......"), TEXT("......#......"), TEXT("....#####...."),
				TEXT("......#......"), TEXT("......#......"), TEXT("............."), TEXT("#...........#"), TEXT("#...........#"), TEXT("###.......###") }, FVector2f(6.5f, 6.5f) };
		case ECursorKind::Locked:
			return { { TEXT("..#####.."), TEXT(".##...##."), TEXT(".##...##."), TEXT(".##...##."), TEXT("#########"), TEXT("#########"), TEXT("####o####"), TEXT("####o####"),
				TEXT("#########"), TEXT("#########") }, FVector2f(4.5f, 5), Red };
		case ECursorKind::LookRight:
			return { { TEXT("#....#...."), TEXT("##...##..."), TEXT(".##...##.."), TEXT("..##...##."), TEXT("...##...##"), TEXT("..##...##."), TEXT(".##...##.."), TEXT("##...##..."),
				TEXT("#....#....") }, FVector2f(10, 4.5f), Amber };
		case ECursorKind::LookDown:
			return Turn(GetGlyph(ECursorKind::LookRight));
		case ECursorKind::LookLeft:
			return Turn(GetGlyph(ECursorKind::LookDown));
		case ECursorKind::LookUp:
			return Turn(GetGlyph(ECursorKind::LookLeft));
		default:
			return { { TEXT("#......."), TEXT("##......"), TEXT("###....."), TEXT("####...."), TEXT("#####..."), TEXT("######.."), TEXT("#######."), TEXT("########"), TEXT("#####..."),
				TEXT("##.##..."), TEXT("#..###.."), TEXT("....##..") }, FVector2f::ZeroVector };
		}
	}

	// Картинка знака для системы: вокруг знака — кайма в одну его точку, каждая точка знака — квадрат со стороной Pixels.
	void* MakeCursor(ICursor& Cursor, const FGlyph& Glyph, int32 Pixels)
	{
		const int32 Rows = Glyph.Rows.Num();
		const int32 Columns = Glyph.Rows[0].Len();
		const auto At = [&Glyph, Rows, Columns](int32 X, int32 Y)
		{
			return X >= 0 && Y >= 0 && X < Columns && Y < Rows ? Glyph.Rows[Y][X] : TEXT('.');
		};
		const int32 Width = (Columns + 2) * Pixels;
		const int32 Height = (Rows + 2) * Pixels;
		TArray<FColor> Image;
		Image.Init(FColor(0, 0, 0, 0), Width * Height);
		for (int32 Y = -1; Y <= Rows; ++Y)
		{
			for (int32 X = -1; X <= Columns; ++X)
			{
				FColor Color = Dark;
				if (At(X, Y) == TEXT('#'))
				{
					Color = Glyph.Fill;
				}
				else if (At(X, Y) == TEXT('.'))
				{
					// Пустая точка рядом со знаком — кайма; вдали от него — прозрачная.
					bool bEdge = false;
					for (int32 Near = 0; Near < 9 && !bEdge; ++Near)
					{
						bEdge = At(X + Near % 3 - 1, Y + Near / 3 - 1) != TEXT('.');
					}
					if (!bEdge)
					{
						continue;
					}
				}
				// Система читает точки побайтно в порядке «красный, зелёный, синий», а FColor хранит их как «синий, зелёный,
				// красный»: красный и синий меняются местами.
				const FColor Bytes(Color.B, Color.G, Color.R, Color.A);
				for (int32 Dot = 0; Dot < Pixels * Pixels; ++Dot)
				{
					Image[((Y + 1) * Pixels + Dot / Pixels) * Width + (X + 1) * Pixels + Dot % Pixels] = Bytes;
				}
			}
		}
		return Cursor.CreateCursorFromRGBABuffer(Image.GetData(), Width, Height, FVector2D((Glyph.Hot.X + 1) / (Columns + 2), (Glyph.Hot.Y + 1) / (Rows + 2)));
	}

	// Картинки создаются один раз на размер кадра и живут до конца программы: игру начинают заново, а они остаются.
	void* Cursors[int32(ECursorKind::Count)] = {};
	int32 BuiltPixels = 0;
	ECursorKind Shown = ECursorKind::Count;
	bool bInstalled = false;
}

EMouseCursor::Type ShowPixelCursor(ECursorKind Kind, int32 ViewportHeight)
{
	const TSharedPtr<ICursor> Cursor = FSlateApplication::Get().GetPlatformCursor();
	if (!Cursor.IsValid() || !Cursor->IsCreateCursorFromRGBABufferSupported() || ViewportHeight <= 0)
	{
		switch (Kind)
		{
		case ECursorKind::Hand:
		case ECursorKind::Approach: return EMouseCursor::Hand;
		case ECursorKind::Palm:     return EMouseCursor::GrabHand;
		case ECursorKind::Grab:     return EMouseCursor::GrabHandClosed;
		default:                    return EMouseCursor::Default;
		}
	}
	const int32 Pixels = FMath::Max(BasePixels, FMath::RoundToInt32(BasePixels * ViewportHeight / DesignHeight));
	if (Pixels != BuiltPixels)
	{
		for (int32 Index = 0; Index < int32(ECursorKind::Count); ++Index)
		{
			Cursors[Index] = MakeCursor(*Cursor, GetGlyph(ECursorKind(Index)), Pixels);
		}
		BuiltPixels = Pixels;
		bInstalled = false;
	}
	if (!bInstalled)
	{
		// Стрелку и руку просят и кнопки меню и экранов: эти знаки встают на место системных.
		Cursor->SetTypeShape(EMouseCursor::Default, Cursors[int32(ECursorKind::Arrow)]);
		Cursor->SetTypeShape(EMouseCursor::Hand, Cursors[int32(ECursorKind::Hand)]);
		bInstalled = true;
		Shown = ECursorKind::Count;
	}
	if (Kind != Shown)
	{
		Shown = Kind;
		Cursor->SetTypeShape(EMouseCursor::Custom, Cursors[int32(Kind)]);
	}
	return EMouseCursor::Custom;
}

void ResetPixelCursors()
{
	if (const TSharedPtr<ICursor> Cursor = FSlateApplication::Get().GetPlatformCursor(); Cursor.IsValid() && bInstalled)
	{
		for (const EMouseCursor::Type Type : { EMouseCursor::Default, EMouseCursor::Hand, EMouseCursor::Custom })
		{
			Cursor->SetTypeShape(Type, nullptr);
		}
	}
	bInstalled = false;
}
