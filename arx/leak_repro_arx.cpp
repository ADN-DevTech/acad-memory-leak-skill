// leak_repro_arx.cpp
// ARX plugin template for reproducing/verifying memory leaks inside AutoCAD.
//
// Build: Visual Studio, AutoCAD SDK (ObjectARX), x64 Release.
// Load:  APPLOAD in AutoCAD, or command-line: acad.exe /b load_plugin.scr
// Run:   Type LEAKTEST at the AutoCAD command prompt.
//
// Placeholders to replace:
//   <ACAD_SDK_ROOT>  — path to ObjectARX SDK include/lib dirs in project properties
//   CONTENT_REPEATS  — adjust payload size
//   ITERATIONS       — number of iterations in the test loop
//
// How to measure memory:
//   Use run_with_metering.ps1 monitoring acad.exe PID, or attach
//   memxperfex.bat with acad.exe PID before running LEAKTEST.

#include <aced.h>
#include <dbmain.h>
#include <dbents.h>     // AcDbMText
#include <acstring.h>
#include <rxregsvc.h>

// ── Repro payload ────────────────────────────────────────────────────────────

static const int CONTENT_REPEATS = 2000;
static const int ITERATIONS      = 50;

static std::wstring buildPayload(bool plain = false)
{
    std::wstring s;
    s.reserve((size_t)CONTENT_REPEATS * 70);
    for (int i = 0; i < CONTENT_REPEATS; ++i) {
        if (plain)
            s += L"The quick brown fox jumps over the lazy dog. ";
        else
            s += L"{\\fArial|b0|i0|c0|p34;The quick brown fox jumps over the lazy dog.} ";
    }
    return s;
}

// ── Command: LEAKTEST ────────────────────────────────────────────────────────

static void cmd_LeakTest()
{
    acutPrintf(L"\nLEAKTEST: %d iterations, AcDbMText::text() on in-memory entity.\n",
               ITERATIONS);

    std::wstring contents = buildPayload(/*plain=*/false);

    // Write one MText to a temp DWG, then read it back each iteration.
    // This exercises the file-loaded code path that triggers the GDI font leak.
    const wchar_t* tmpDwg = L"C:\\temp\\leaktest_acad.dwg";

    // --- Write phase ---
    {
        AcDbDatabase genDb(Adesk::kTrue, Adesk::kFalse);
        AcDbBlockTable* bt = nullptr;
        genDb.getBlockTable(bt, AcDb::kForRead);
        AcDbBlockTableRecord* ms = nullptr;
        bt->getAt(ACRX_T("*Model_Space"), ms, AcDb::kForWrite);
        bt->close();

        AcDbMText* mt = new AcDbMText();
        mt->setContents(contents.c_str());
        AcDbObjectId id;
        ms->appendAcDbEntity(id, mt);
        mt->close();
        ms->close();

        Acad::ErrorStatus es = genDb.saveAs(tmpDwg);
        acutPrintf(L"  saveAs => %d  path=%s\n", (int)es, tmpDwg);
        if (es != Acad::eOk) return;
    }

    // --- Read/call phase ---
    for (int i = 0; i < ITERATIONS; ++i)
    {
        AcDbDatabase iterDb(Adesk::kFalse);
        Acad::ErrorStatus es = iterDb.readDwgFile(tmpDwg);
        if (es != Acad::eOk) {
            acutPrintf(L"  readDwgFile failed at iter %d: %d\n", i, (int)es);
            break;
        }

        AcDbBlockTable* bt = nullptr;
        iterDb.getBlockTable(bt, AcDb::kForRead);
        AcDbBlockTableIterator* bit = nullptr;
        bt->newIterator(bit);
        bool found = false;
        while (bit && !bit->done() && !found) {
            AcDbBlockTableRecord* rec = nullptr;
            if (bit->getRecord(rec, AcDb::kForRead) == Acad::eOk) {
                AcDbBlockTableRecordIterator* rit = nullptr;
                rec->newIterator(rit);
                while (rit && !rit->done() && !found) {
                    AcDbEntity* ent = nullptr;
                    if (rit->getEntity(ent, AcDb::kForRead) == Acad::eOk) {
                        AcDbMText* mt = AcDbMText::cast(ent);
                        if (mt) {
                            AcString out;
                            mt->text(out);  // <-- call under test
                            found = true;
                        }
                        ent->close();
                    }
                    rit->step();
                }
                delete rit;
                rec->close();
            }
            bit->step();
        }
        delete bit;
        bt->close();

        if ((i + 1) % 10 == 0 || i == 0)
            acutPrintf(L"  iter %d done\n", i + 1);
    }

    acutPrintf(L"LEAKTEST complete. Check Private Bytes in Task Manager or run_with_metering.ps1.\n");
}

// ── ARX entry points ─────────────────────────────────────────────────────────

extern "C" AcRx::AppRetCode acrxEntryPoint(AcRx::AppMsgCode msg, void* pkt)
{
    switch (msg) {
    case AcRx::kInitAppMsg:
        acrxDynamicLinker->unlockApplication(pkt);
        acrxDynamicLinker->registerAppMDIAware(pkt);
        acedRegCmds->addCommand(
            ACRX_T("LEAKREPRO_CMDS"),
            ACRX_T("LEAKTEST"),
            ACRX_T("LEAKTEST"),
            ACRX_CMD_MODAL,
            cmd_LeakTest);
        acutPrintf(L"\nLeakRepro ARX loaded. Type LEAKTEST to run.\n");
        break;

    case AcRx::kUnloadAppMsg:
        acedRegCmds->removeGroup(ACRX_T("LEAKREPRO_CMDS"));
        break;

    default:
        break;
    }
    return AcRx::kRetOK;
}
