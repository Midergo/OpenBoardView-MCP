#include "BoardFormat.h"

#include "ADFile.h"
#include "ASCFile.h"
#include "BDVFile.h"
#include "BRD2File.h"
#include "BRDAllegroFile.h"
#include "BRDFile.h"
#include "BVR3File.h"
#include "BVRFile.h"
#include "CADFile.h"
#include "CSTFile.h"
#include "FZFile.h"
#include "GenCADFile.h"
#include "XZZPCBFile.h"

#include "utils.h"

BoardFormat DetectBoardFormat(const filesystem::path &filepath, std::vector<char> &buffer) {
	// Encrypted formats cannot be verified by content, trust the extension
	// exactly like the loader does.
	if (check_fileext(filepath, ".fz")) return BoardFormat::FZ;
	if (check_fileext(filepath, ".cae")) return BoardFormat::CAE;
	if (check_fileext(filepath, ".bom") || check_fileext(filepath, ".asc")) return BoardFormat::ASC;
	if (GenCADFile::verifyFormat(buffer)) return BoardFormat::GenCAD;
	if (ADFile::verifyFormat(buffer)) return BoardFormat::AD;
	if (CADFile::verifyFormat(buffer)) return BoardFormat::CAD;
	if (check_fileext(filepath, ".cst")) return BoardFormat::CST;
	if (BRDFile::verifyFormat(buffer)) return BoardFormat::BRD;
	if (BRD2File::verifyFormat(buffer)) return BoardFormat::BRD2;
	if (BDVFile::verifyFormat(buffer)) return BoardFormat::BDV;
	if (BVRFile::verifyFormat(buffer)) return BoardFormat::BVR;
	if (BVR3File::verifyFormat(buffer)) return BoardFormat::BVR3;
	if (BRDAllegroFile::verifyFormat(buffer)) return BoardFormat::Allegro;
	if (XZZPCBFile::verifyFormat(buffer)) return BoardFormat::XZZPCB;
	return BoardFormat::Unknown;
}

BoardFormat DetectTrustedExtensionFormat(const filesystem::path &filepath) {
	if (check_fileext(filepath, ".fz")) return BoardFormat::FZ;
	if (check_fileext(filepath, ".cae")) return BoardFormat::CAE;
	if (check_fileext(filepath, ".bom") || check_fileext(filepath, ".asc")) return BoardFormat::ASC;
	if (check_fileext(filepath, ".cst")) return BoardFormat::CST;
	return BoardFormat::Unknown;
}

const char *BoardFormatName(BoardFormat format) {
	switch (format) {
		case BoardFormat::FZ: return "FZ";
		case BoardFormat::CAE: return "CAE";
		case BoardFormat::ASC: return "ASC";
		case BoardFormat::GenCAD: return "GenCAD";
		case BoardFormat::AD: return "Altium";
		case BoardFormat::CAD: return "CAD";
		case BoardFormat::CST: return "CST";
		case BoardFormat::BRD: return "BRD";
		case BoardFormat::BRD2: return "BRD2";
		case BoardFormat::BDV: return "BDV";
		case BoardFormat::BVR: return "BVR";
		case BoardFormat::BVR3: return "BVR3";
		case BoardFormat::Allegro: return "Allegro";
		case BoardFormat::XZZPCB: return "XZZPCB";
		default: return "Desconocido";
	}
}
