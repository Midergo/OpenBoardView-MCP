#pragma once

#include <vector>

#include "filesystem_impl.h"

// Board file formats supported by OpenBoardView, as identified by
// DetectBoardFormat(). Keep the detection order in sync with the parsers.
enum class BoardFormat {
	Unknown = 0,
	FZ,
	CAE,
	ASC,
	GenCAD,
	AD,
	CAD,
	CST,
	BRD,
	BRD2,
	BDV,
	BVR,
	BVR3,
	Allegro, // recognized but intentionally unsupported (placeholder parser)
	XZZPCB,
};

// Identifies the board format from its path and contents. The detection order
// mirrors the one historically used by BoardView::LoadFile().
BoardFormat DetectBoardFormat(const filesystem::path &filepath, std::vector<char> &buffer);

// Returns the format for encrypted/extension-trusted formats (.fz, .cae, .asc,
// .bom, .cst) without needing to read the file, or Unknown if the contents must
// be inspected.
BoardFormat DetectTrustedExtensionFormat(const filesystem::path &filepath);

// Human readable short name for a format (never null).
const char *BoardFormatName(BoardFormat format);
