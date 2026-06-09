// Minimal reproduction of a memory leak in AcDbMText::text() in RealDWG.
//
// Symptom:
//   When AcDbMText is loaded via AcDbDatabase::readDwgFile() and text() is
//   called on it, RealDWG leaks into an internal pool allocator. The leak
//   is proportional to MText content size and accelerates with format codes
//   (e.g. \f, \C, \H). The leaked memory is only released by acdbCleanUp()
//   at process shutdown -- closing the entity and destroying the AcDbDatabase
//   do not return it.
//
// The same content set on an in-memory AcDbMText (no readDwgFile) does NOT
// leak when text() is called on it.
//
// See README.md for full reproduction guide, measurements, and analysis.
//
// MIT licensed.

#include <iostream>
#include <string>
#include <filesystem>
#include <windows.h>

#include <dbapserv.h>
#include <dbents.h>
#include <rxregsvc.h>

namespace
{

    class MinimalHost : public AcDbHostApplicationServices
    {
    public:
        MinimalHost()
        {
        }

        Acad::ErrorStatus getRoamableRootFolder(const ACHAR *&folder) override
        {
            Acad::ErrorStatus ret = Acad::eOk;
            static ACHAR buf[MAX_PATH] = L"\0";
            if (buf[0] == 0)
            {
                if (GetModuleFileNameW(NULL, buf, MAX_PATH) == 0)
                    ret = Acad::eRegistryAccessError;
            }
            folder = buf;
            return ret;
        }

        Acad::ErrorStatus getLocalRootFolder(const ACHAR *&folder) override
        {
            Acad::ErrorStatus ret = Acad::eOk;
            static ACHAR buf[MAX_PATH] = L"\0";
            if (buf[0] == 0)
            {
                if (GetModuleFileNameW(NULL, buf, MAX_PATH) == 0)
                    ret = Acad::eRegistryAccessError;
            }
            folder = buf;
            return ret;
        }

        const ACHAR *getAlternateFontName() const override { return L"txt.shx"; }

        Acad::ErrorStatus findFile(
            ACHAR *pathBuffer, int pathBufferSize, const ACHAR *inputFile,
            AcDbDatabase * /*db*/, AcDbHostApplicationServices::FindFileHint hint) override
        {
            ACHAR ext[5] = {0};
            switch (hint)
            {
            case kCompiledShapeFile:
                wcscpy_s(ext, L".shx");
                break;
            case kTrueTypeFontFile:
                wcscpy_s(ext, L".ttf");
                break;
            case kPatternFile:
                wcscpy_s(ext, L".pat");
                break;
            case kARXApplication:
                wcscpy_s(ext, L".dbx");
                break;
            case kFontMapFile:
                wcscpy_s(ext, L".fmp");
                break;
            case kXRefDrawing:
                wcscpy_s(ext, L".dwg");
                break;
            default:
                ext[0] = 0;
                break;
            }
            ACHAR *filePart;
            DWORD result = SearchPathW(NULL, inputFile, ext, pathBufferSize, pathBuffer, &filePart);
            if (result && result < (DWORD)pathBufferSize)
                return Acad::eOk;
            else
                return Acad::eFileNotFound;
        }

        bool notifyCorruptDrawingFoundOnOpen(AcDbObjectId id, Acad::ErrorStatus status) override
        {
            return false;
        }
    };

    void sleepFromEnv(const wchar_t *name)
    {
        wchar_t buf[32] = {};
        if (GetEnvironmentVariableW(name, buf, 32))
        {
            DWORD ms = (DWORD)_wtoi(buf);
            std::wcout << name << L"----Take Snapshot here----" << ms << L" ms" << std::endl;
            Sleep(ms);
        }
    }

} // anonymous namespace

int wmain(int argc, wchar_t *argv[])
{
    if (argc < 2)
    {
        std::wcout
            << L"AcDbMText::text() leak reproduction.\n"
            << L"Place exe in RealDWG 2027 SDK root folder.\n"
            << L"\n"
            << L"Usage: helloworld.exe <iterations> [<mode>] [<dwg-path>]\n"
            << L"\n"
            << L"  <iterations>    Number of repro loop iterations (e.g., 300)\n"
            << L"  <mode>          shared | newentity | newdb | readfile | writeread (default: writeread)\n"
            << L"  <dwg-path>      Path to .dwg file for readfile mode\n"
            << L"\n"
            << L"Environment variables:\n"
            << L"  MODE              Execution mode (default: writeread)\n"
            << L"  CONTENT_REPEATS   Payload repeats (default: 2000)\n"
            << L"  CONTENT_PLAIN     '1' = plain text, '0' = formatted (default: 0)\n"
            << L"  USE_RTF           '1' = use contentsRTF() instead of text()\n"
            << L"  PAUSE_BEFORE_MS   Sleep before loop (for baseline snapshot)\n"
            << L"  PAUSE_AFTER_MS    Sleep after loop (for peak snapshot)\n";
        return 1;
    }

    int iters = std::stoi(argv[1]);
    wchar_t const *mode_arg = (argc >= 3) ? argv[2] : L"writeread";
    wchar_t const *dwgPath = (argc >= 4) ? argv[3] : nullptr;

    try
    {
        MinimalHost host;
        acdbSetHostApplicationServices(&host);
        acdbValidateSetup(AcLocale(L"en", L"us"));

        // An MText needs a working database back-ref.
        AcDbDatabase db(Adesk::kFalse);
        acdbHostApplicationServices()->setWorkingDatabase(&db);

        // Build the MText payload.
        wchar_t cbuf[32] = {};
        int repeats = 2000;
        if (GetEnvironmentVariableW(L"CONTENT_REPEATS", cbuf, 32))
            repeats = _wtoi(cbuf);
        bool plain = false;
        wchar_t pbuf[8] = {};
        if (GetEnvironmentVariableW(L"CONTENT_PLAIN", pbuf, 8))
            plain = (pbuf[0] == L'1');

        std::wstring contents;
        contents.reserve((size_t)repeats * 68);
        if (plain)
        {
            for (int i = 0; i < repeats; ++i)
                contents += L"The quick brown fox jumps over the lazy dog. ";
        }
        else
        {
            for (int i = 0; i < repeats; ++i)
                contents += L"{\\fArial|b0|i0|c0|p34;The quick brown fox jumps over the lazy dog.} ";
        }

        wchar_t modeBuf[32] = L"writeread";
        GetEnvironmentVariableW(L"MODE", modeBuf, 32);
        std::wstring mode(mode_arg);
        // Override environment variable with command line arg if provided
        if (argc >= 3)
            mode = mode_arg;
        else
            mode = modeBuf;

        // USE_RTF=1 swaps the leaking call AcDbMText::text() for AcDbMText::contentsRTF().
        // Same iteration loop and same entity, but the alternative API does not trigger
        // the leak -- useful as a negative control.
        wchar_t rtfBuf[8] = {};
        bool useRtf = GetEnvironmentVariableW(L"USE_RTF", rtfBuf, 8) && rtfBuf[0] == L'1';

        // writeread: produce a temp DWG with one MText, then continue as readfile.
        std::wstring generatedDwg;
        if (mode == L"writeread")
        {
            wchar_t outPath[1024] = {};
            if (!GetEnvironmentVariableW(L"WRITE_PATH", outPath, 1024))
            {
                // Default: in current directory.
                wcsncpy_s(outPath, L".\\generated.dwg", _TRUNCATE);
            }

            AcDbDatabase genDb(Adesk::kTrue, Adesk::kFalse);
            AcDbBlockTable *bt = nullptr;
            genDb.getBlockTable(bt, AcDb::kForRead);
            AcDbBlockTableRecord *msRec = nullptr;
            bt->getAt(L"*Model_Space", msRec, AcDb::kForWrite);
            bt->close();

            AcDbMText *mt = new AcDbMText();
            mt->setContents(contents.c_str());
            AcDbObjectId mid;
            msRec->appendAcDbEntity(mid, mt);
            mt->close();
            msRec->close();

            Acad::ErrorStatus sv = genDb.saveAs(outPath);
            std::wcout << L"  saveAs => " << sv << L"  path=" << outPath << std::endl;
            generatedDwg = outPath;
            dwgPath = generatedDwg.c_str();
            mode = L"readfile";
        }

        std::wcout
            << L"AcDbMText::text() leak reproduction initialized.\n"
            << L"  Contents wchar count: " << contents.length() << L"\n"
            << L"  Iterations:           " << iters << L"\n"
            << L"  Mode:                 " << mode << L"\n"
            << L"  Call:                 " << (useRtf ? L"contentsRTF()" : L"text()") << L"\n"
            << std::flush;

        sleepFromEnv(L"PAUSE_BEFORE_MS");

        AcDbMText *pSharedMText = nullptr;
        if (mode == L"shared")
        {
            pSharedMText = new AcDbMText();
            pSharedMText->setContents(contents.c_str());
        }

        for (int i = 0; i < iters; ++i)
        {
            AcString out;
            Acad::ErrorStatus s = Acad::eOk;

            if (mode == L"shared")
            {
                s = useRtf ? pSharedMText->contentsRTF(out) : pSharedMText->text(out);
            }
            else if (mode == L"newdb")
            {
                AcDbDatabase iterDb(Adesk::kFalse);
                AcDbDatabase *prev = host.workingDatabase();
                host.setWorkingDatabase(&iterDb);
                AcDbMText *pM = new AcDbMText();
                pM->setContents(contents.c_str());
                s = useRtf ? pM->contentsRTF(out) : pM->text(out);
                delete pM;
                host.setWorkingDatabase(prev);
            }
            else if (mode == L"readfile")
            {
                if (!dwgPath)
                {
                    std::wcerr << L"MODE=readfile requires <dwg-path> argument." << std::endl;
                    s = Acad::eFilerError;
                    break;
                }
                AcDbDatabase iterDb(Adesk::kFalse);
                AcDbDatabase *prev = host.workingDatabase();
                host.setWorkingDatabase(&iterDb);
                s = iterDb.readDwgFile(dwgPath);
                if (s == Acad::eOk)
                {
                    AcDbBlockTable *bt = nullptr;
                    s = iterDb.getBlockTable(bt, AcDb::kForRead);
                    if (s == Acad::eOk)
                    {
                        AcDbBlockTableIterator *it = nullptr;
                        bt->newIterator(it);
                        bool got = false;
                        while (it && !it->done() && !got)
                        {
                            AcDbBlockTableRecord *rec = nullptr;
                            if (it->getRecord(rec, AcDb::kForRead) == Acad::eOk)
                            {
                                AcDbBlockTableRecordIterator *rit = nullptr;
                                rec->newIterator(rit);
                                while (rit && !rit->done() && !got)
                                {
                                    AcDbEntity *ent = nullptr;
                                    if (rit->getEntity(ent, AcDb::kForRead) == Acad::eOk)
                                    {
                                        AcDbMText *mt = AcDbMText::cast(ent);
                                        if (mt)
                                        {
                                            if (useRtf)
                                                mt->contentsRTF(out); // negative control: same loop, no leak
                                            else
                                                mt->text(out); // <-- the leaking call
                                            got = true;
                                        }
                                        ent->close();
                                    }
                                    rit->step();
                                }
                                delete rit;
                                rec->close();
                            }
                            it->step();
                        }
                        delete it;
                        bt->close();
                    }
                }
                host.setWorkingDatabase(prev);
            }
            else
            {
                // newentity (default): new in-memory MText per iter, same db.
                AcDbMText *pM = new AcDbMText();
                pM->setContents(contents.c_str());
                s = useRtf ? pM->contentsRTF(out) : pM->text(out);
                delete pM;
            }

            if (s != Acad::eOk)
            {
                std::wcerr << L"text() failed with " << s << L" at iter " << i << std::endl;
                break;
            }
            if (i == 0 || ((i + 1) % 5) == 0)
                std::wcout << L"  iter " << (i + 1)
                << L"  text len=" << out.length()
                << std::endl;
        }

        sleepFromEnv(L"PAUSE_AFTER_MS");

        delete pSharedMText;
        host.setWorkingDatabase(nullptr);

        acdbCleanUp();
    }
    catch (std::exception const &e)
    {
        std::wcerr << L"Exception: " << e.what() << std::endl;
        return -1;
    }

    return 0;
}
