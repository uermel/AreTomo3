#include "CFindCtfInc.h"
#include <stdio.h>
#include <memory.h>
#include <string.h>

using namespace McAreTomo::AreTomo::FindCtf;

static float s_fD2R = 0.017453f;

CLoadCtfResults::CLoadCtfResults(void)
{
	m_bLoaded = false;
}

CLoadCtfResults::~CLoadCtfResults(void)
{
}
 
bool CLoadCtfResults::DoIt(int iNthGpu, bool bFromInput)
{
	m_iNthGpu = iNthGpu;
	m_bLoaded = false;
	//-----------------
	CInput* pInput = CInput::GetInstance();
	CAtInput* pAtInput = CAtInput::GetInstance();
	//-----------------
	MD::CTsPackage* pTsPkg = MD::CTsPackage::GetInstance(m_iNthGpu);
	MD::CTiltSeries* pTiltSeries = pTsPkg->GetSeries(0);
	//-----------------
	MD::CCtfParam ctfParam;
	ctfParam.Setup(pInput->m_iKv, pInput->m_fCs, 
	   pAtInput->m_fAmpContrast, pTiltSeries->m_fPixSize);
	//-----------------
	MD::CCtfResults* pCtfResults = MD::CCtfResults::GetInstance(m_iNthGpu);
	int aiTileSize[] = {pAtInput->m_iCtfTileSize, pAtInput->m_iCtfTileSize};
	pCtfResults->Setup(pTiltSeries->m_aiStkSize[2], aiTileSize, &ctfParam);
	//-----------------
	char acCtfFile[256] = {'\0'};
	bool bInDir = true;
	CSaveCtfResults::GenFileName(m_iNthGpu, bInDir, acCtfFile);
	strcat(acCtfFile, ".txt");
	m_bLoaded = mLoadFittings(acCtfFile);
	//-----------------
	return m_bLoaded;
}

bool CLoadCtfResults::mLoadFittings(const char* pcCtfFile)
{
	MD::CCtfResults* pCtfResults = MD::CCtfResults::GetInstance(m_iNthGpu);
	int iNumImgs = pCtfResults->m_iNumImgs;
	int iNumCols = 6;
	//-----------------
	MD::CTsPackage* pTsPkg = MD::CTsPackage::GetInstance(m_iNthGpu);
	MD::CTiltSeries* pTiltSeries = pTsPkg->GetSeries(0);
	//-----------------
	FILE* pFile = fopen(pcCtfFile, "rt");
	if(pFile == 0L) return false;
	//-----------------
	int iSize = iNumImgs * iNumCols;
	int* piTilts = new int[iNumImgs];
	float* pfRes = new float[iSize];
	memset(piTilts, 0, sizeof(int) * iNumImgs);
	memset(pfRes, 0, sizeof(float) * iSize);
	//-----------------
	int iNumReads = 0;
	int iMinIdx = 1000000;
	char acLine[512] = {'\0'};
	int iDfHand = 0;
	bool bHandAtAln = false; // column 8 as written by CSaveCtfResults
	//-----------------
	const char* pcFormat7 = "%d %f %f %f %f %f %f";
	const char* pcFormat8 = "%d %f %f %f %f %f %f %d";
	while(!feof(pFile))
	{	memset(acLine, 0, sizeof(acLine));
		char* pcRet = fgets(acLine, 512, pFile);
		if(pcRet == 0L) continue;
		if(acLine[0] == '#')
		{	if(strstr(acLine, CSaveCtfResults::m_pcDfHandTag) != 0L)
			{	bHandAtAln = true;
			}
			continue;
		}
		//----------------
		int j = iNumReads * iNumCols;
		int iItems = sscanf(&acLine[1], pcFormat8,
		   &piTilts[iNumReads], &pfRes[j], 
		   &pfRes[j+1], &pfRes[j+2], &pfRes[j+3], 
		   &pfRes[j+4], &pfRes[j+5], &iDfHand);
		if(iItems == 7) iDfHand = 0;
		//----------------
		if(piTilts[iNumReads] < iMinIdx) 
		{	iMinIdx = piTilts[iNumReads];
		}
		iNumReads += 1;
	}
	fclose(pFile);
	//-----------------
	if(iNumReads == iNumImgs)
	{	for(int i=0; i<iNumImgs; i++)
		{	int j = i * 6;
			int iTilt = piTilts[i] - iMinIdx;
			float fPhase = pfRes[j+3] / s_fD2R;
			//---------------
			pCtfResults->SetTilt(iTilt, 
			   pTiltSeries->m_pfTilts[iTilt]);
			pCtfResults->SetDfMax(iTilt, pfRes[j]);
			pCtfResults->SetDfMin(iTilt, pfRes[j+1]);
			pCtfResults->SetAzimuth(iTilt, pfRes[j+2]);
			pCtfResults->SetExtPhase(iTilt, fPhase);
			pCtfResults->SetScore(iTilt, pfRes[j+4]);
			pCtfResults->SetCtfRes(iTilt, pfRes[j+5]);
		}
		//-------------------------------------------
		// 1. Column 8 is dfHand relative to the .aln
		//    tilt axis (CSaveCtfResults).
		// 2. Earlier versions wrote the hand test
		//    result before the 180-degree rotation of
		//    the tilt axis, with the opposite sign.
		//    With the default -TiltAxis their .aln has
		//    dfHand -1 (z-axis to the electron source),
		//    which is assumed for these files.
		//-------------------------------------------
		if(bHandAtAln && (iDfHand == 1 || iDfHand == -1))
		{	pCtfResults->m_iDfHand = iDfHand;
		}
		else 
		{	pCtfResults->m_iDfHand = -1;
			printf("GPU %d: _CTF.txt of an earlier version, "
			   "dfHand -1 is assumed.\n\n", m_iNthGpu);
		}
		m_bLoaded = true;
		//pCtfResults->DisplayAll();
	}
	else 
	{	m_bLoaded = false;
		pCtfResults->Clean();
	}
	//-----------------
	if(piTilts != 0L) delete[] piTilts;
	if(pfRes != 0L) delete[] pfRes;
	//-----------------
	return m_bLoaded;
}
