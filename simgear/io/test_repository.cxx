// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText: 2016 James Turner <zakalawe@mac.com>

#include <cassert>
#include <cstdlib>
#include <errno.h>
#include <fcntl.h>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>

#include <simgear/simgear_config.h>

#include "HTTPClient.hxx"
#include "HTTPRepository.hxx"
#include "HTTPTestApi_private.hxx"
#include "test_HTTP.hxx"

#include <simgear/misc/strutils.hxx>
#include <simgear/misc/sg_hash.hxx>
#include <simgear/timing/timestamp.hxx>
#include <simgear/debug/logstream.hxx>
#include <simgear/misc/sg_dir.hxx>
#include <simgear/io/iostreams/sgstream.hxx>
#include <simgear/structure/exception.hxx>
#include <simgear/structure/callback.hxx>

#include <simgear/io/sg_file.hxx>

using namespace simgear;

using TestApi = simgear::HTTP::TestApi;

std::string dataForFile(const std::string& parentName, const std::string& name, int revision)
{
    if (name == "zeroByteFile") {
        return {};
    }

    std::ostringstream os;
    // random content but which definitely depends on our tree location
    // and revision.
    for (int i=0; i<100; ++i) {
        os << i << parentName << "_" << name << "_" << revision;
    }

    return os.str();
}

std::string hashForData(const std::string& d)
{
    simgear::sha1nfo info;
    sha1_init(&info);
    sha1_write(&info, d.data(), d.size());
    return strutils::encodeHex(sha1_result(&info), HASH_LENGTH);
}

class TestRepoEntry;
using AccessCallback = std::function<void(TestRepoEntry &entry)>;

class TestRepoEntry
{
public:
    TestRepoEntry(TestRepoEntry* parent, const std::string& name, bool isDir);
    ~TestRepoEntry();

    TestRepoEntry* parent;
    std::string name;

    std::string indexLine() const;

    std::string hash() const;

    std::vector<TestRepoEntry*> children;

    size_t sizeInBytes() const
    {
        return data().size();
    }

    bool isDir;
    int revision; // for files
    int requestCount;
    bool getWillFail;
    bool returnCorruptData;
    mutable std::string cachedSHA;

    AccessCallback accessCallback;

    void clearRequestCounts();

    void clearFailFlags();

    void setGetWillFail(bool b)
    {
        getWillFail = b;
    }

    void setReturnCorruptData(bool d)
    {
        returnCorruptData = d;
    }

    std::string pathInRepo() const
    {
        return parent ? (parent->pathInRepo() + "/" + name) : name;
    }

    std::string data() const;

    void defineFile(const std::string& path, int rev = 1)
    {
        string_list pathParts = strutils::split(path, "/");
        if (pathParts.size() == 1) {
            children.push_back(new TestRepoEntry(this, pathParts.front(), false));
            children.back()->revision = rev;
        } else {
            // recurse
            TestRepoEntry* c = childEntry(pathParts.front());
            if (!c) {
                // define a new directory child
                c = new TestRepoEntry(this, pathParts.front(), true);
                children.push_back(c);
            }

            size_t frontPartLength = pathParts.front().size();
            c->defineFile(path.substr(frontPartLength + 1), rev);
        }
    }

    TestRepoEntry* findEntry(const std::string& path)
    {
        if (path.empty()) {
            return this;
        }

        string_list pathParts = strutils::split(path, "/");
        TestRepoEntry* entry = childEntry(pathParts.front());
        if (pathParts.size() == 1) {
            return entry; // might be NULL
        }

        if (!entry) {
            std::cerr << "bad path: " << path << std::endl;
            return NULL;
        }

        size_t part0Length = pathParts.front().size() + 1;
        return entry->findEntry(path.substr(part0Length));
    }

    TestRepoEntry* childEntry(const std::string& name) const
    {
        assert(isDir);
        for (size_t i=0; i<children.size(); ++i) {
            if (children[i]->name == name) {
                return children[i];
            }
        }

        return NULL;
    }

    void removeChild(const std::string& name)
    {
        std::vector<TestRepoEntry*>::iterator it;
        for (it = children.begin(); it != children.end(); ++it) {
            if ((*it)->name == name) {
                delete *it;
                children.erase(it);
                return;
            }
        }
        std::cerr << "child not found:" << name << std::endl;
    }
};

TestRepoEntry::TestRepoEntry(TestRepoEntry* pr, const std::string& nm, bool d) :
    parent(pr), name(nm), isDir(d)
{
    revision = 2;
    requestCount = 0;
    getWillFail = false;
    returnCorruptData = false;
}

TestRepoEntry::~TestRepoEntry()
{
    for (size_t i=0; i<children.size(); ++i) {
        delete children[i];
    }
}

std::string TestRepoEntry::data() const
{
    if (isDir) {
        std::ostringstream os;
        os << "version:1\n";
        os << "path:" << pathInRepo() << "\n";
        for (size_t i=0; i<children.size(); ++i) {
            os << children[i]->indexLine() << "\n";
        }
        return os.str();
    } else {
        return dataForFile(parent->name, name, revision);
    }
}

std::string TestRepoEntry::indexLine() const
{
    std::ostringstream os;
    os << (isDir ? "d:" : "f:") << name << ":" << hash()
        << ":" << sizeInBytes();
    return os.str();
}

std::string TestRepoEntry::hash() const
{
    simgear::sha1nfo info;
    sha1_init(&info);
    std::string d(data());
    sha1_write(&info, d.data(), d.size());
    cachedSHA = strutils::encodeHex(sha1_result(&info), HASH_LENGTH);
    return cachedSHA;
}

void TestRepoEntry::clearRequestCounts()
{
    requestCount = 0;
    if (isDir) {
        for (size_t i=0; i<children.size(); ++i) {
            children[i]->clearRequestCounts();
        }
    }
}

void TestRepoEntry::clearFailFlags()
{
    getWillFail = false;
    returnCorruptData = false;

    if (isDir) {
        for (size_t i=0; i<children.size(); ++i) {
            children[i]->clearFailFlags();
        }
    }
}

TestRepoEntry* global_repo = NULL;
std::mutex global_repo_mutex;

std::string test_computeHashForPath(const SGPath& p)
{
    if (!p.exists())
        return std::string();
    sha1nfo info;
    sha1_init(&info);
    char* buf = static_cast<char*>(malloc(1024 * 1024));
	assert(buf);
    size_t readLen;

    SGBinaryFile f(p);
    f.open(SG_IO_IN);

    while ((readLen = f.read(buf, 1024 * 1024)) > 0) {
        sha1_write(&info, buf, readLen);
    }

	f.close();
	free(buf);

    std::string hashBytes((char*) sha1_result(&info), HASH_LENGTH);
    return strutils::encodeHex(hashBytes);
}

void verifyFileState(const SGPath& fsRoot, const std::string& relPath)
{
    TestRepoEntry* entry = global_repo->findEntry(relPath);
    if (!entry) {
        throw sg_error("Missing test repo entry", relPath);
    }

    SGPath p(fsRoot);
    p.append(relPath);
    if (!p.exists()) {
        throw sg_error("Missing file system entry", relPath);
    }

    std::string hashOnDisk = test_computeHashForPath(p);
    if (hashOnDisk != entry->hash()) {
        throw sg_error("Checksum mismatch", relPath);
    }
}

void verifyFileNotPresent(const SGPath& fsRoot, const std::string& relPath)
{
    SGPath p(fsRoot);
    p.append(relPath);
    if (p.exists()) {
        throw sg_error("Present file system entry", relPath);
    }
}

// Check that a directory within a local repo clone has the expected index file
// name. Pass expectNewName=true to assert 'dirindex.txt' is present, or false
// to assert the legacy '.dirindex' is present.
void verifyIndexFileName(const SGPath& fsRoot, const std::string& relDir, bool expectNewName)
{
    SGPath dirPath(fsRoot);
    if (!relDir.empty()) {
        dirPath.append(relDir);
    }

    const SGPath newNamePath = dirPath / "dirindex.txt";
    const SGPath oldNamePath = dirPath / ".dirindex";
    const std::string label = relDir.empty() ? "(root)" : relDir;

    if (expectNewName) {
        if (!newNamePath.exists()) {
            throw sg_error("Expected dirindex.txt but not found in dir", label);
        }
    } else {
        if (!oldNamePath.exists()) {
            throw sg_error("Expected .dirindex but not found in dir", label);
        }
        // Also assert the new name has NOT been written, so that tests which
        // check "this directory was not re-fetched" are not vacuously satisfied
        // by a bug that writes dirindex.txt everywhere.
        if (newNamePath.exists()) {
            throw sg_error("Found unexpected dirindex.txt in dir expected to keep legacy name", label);
        }
    }
}

// Recursively rename every 'dirindex.txt' to '.dirindex' and delete every
// '.dirhash' under 'path'.  Used to simulate a local clone that was last
// written by an older client that stored index files with the legacy name.
void convertToLegacyIndexFiles(const SGPath& path)
{
    SGPath newIndex = path / "dirindex.txt";
    SGPath oldIndex = path / ".dirindex";
    SGPath hashFile = path / ".dirhash";

    if (newIndex.exists()) {
        if (!newIndex.rename(oldIndex)) {
            throw sg_io_exception("convertToLegacyIndexFiles: failed to rename dirindex.txt", path);
        }
    }
    if (hashFile.exists()) {
        hashFile.remove();
    }

    simgear::Dir d(path);
    PathList subdirs = d.children(Dir::TYPE_DIR | Dir::NO_DOT_OR_DOTDOT);
    for (const auto& subdir : subdirs) {
        convertToLegacyIndexFiles(subdir);
    }
}

void verifyRequestCount(const std::string& relPath, int count)
{
    TestRepoEntry* entry = global_repo->findEntry(relPath);
    if (!entry) {
        throw sg_error("Missing test repo entry", relPath);
    }

    if (entry->requestCount != count) {
        throw sg_exception("Bad request count", relPath);
    }
}

void createFile(const SGPath& basePath, const std::string& relPath, int revision)
{
    string_list comps = strutils::split(relPath, "/");

    SGPath p(basePath);
    p.append(relPath);

    simgear::Dir d(p.dir());
    d.create(0700);

    std::string prName = comps.at(comps.size() - 2);
    {
        sg_ofstream f(p, std::ios::trunc | std::ios::out);
        f << dataForFile(prName, comps.back(), revision);
    }
}

TestServer testServer;

enum class DirIndexServerMode { NewStyle,
                                LegacyStyle };
DirIndexServerMode g_serverMode = DirIndexServerMode::NewStyle;

void setupRepoRoutes()
{
    testServer.svr.Get(R"(/repo/(.*))", [](const httplib::Request& req, httplib::Response& res) {
        std::lock_guard<std::mutex> lock(global_repo_mutex);

        std::string repoPath = req.matches[1];
        bool lookingForDir = false;

        // Check for new-style index filename
        std::string::size_type suffix = repoPath.find("dirindex.txt");
        if (suffix != std::string::npos) {
            if (g_serverMode == DirIndexServerMode::LegacyStyle) {
                res.status = 404;
                res.set_content("legacy server: not serving dirindex.txt", "text/plain");
                return;
            }
            lookingForDir = true;
            if (suffix > 0) {
                suffix--; // trim the preceding '/'
            }
            repoPath = repoPath.substr(0, suffix);
        }

        // Check for legacy-style index filename
        if (!lookingForDir) {
            std::string::size_type legacySuffix = repoPath.find(".dirindex");
            if (legacySuffix != std::string::npos) {
                if (g_serverMode == DirIndexServerMode::NewStyle) {
                    res.status = 404;
                    res.set_content("new server: not serving .dirindex", "text/plain");
                    return;
                }
                lookingForDir = true;
                if (legacySuffix > 0) {
                    legacySuffix--; // trim the preceding '/'
                }
                repoPath = repoPath.substr(0, legacySuffix);
            }
        }

        if (repoPath.find("/") == 0) {
            repoPath = repoPath.substr(1);
        }

        TestRepoEntry* entry = global_repo->findEntry(repoPath);
        if (!entry) {
            res.status = 404;
            res.set_content("unknown repo path:" + repoPath, "text/plain");
            return;
        }

        if (entry->isDir != lookingForDir) {
            res.status = 404;
            res.set_content("mismatched path type:" + repoPath, "text/plain");
            return;
        }

        if (entry->accessCallback) {
            entry->accessCallback(*entry);
        }

        if (entry->getWillFail) {
            res.status = 404;
            res.set_content("entry marked to fail explicitly:" + repoPath, "text/plain");
            return;
        }

        entry->requestCount++;

        std::string content;
        if (entry->returnCorruptData) {
            content = dataForFile("!$\xc2\xa3$!" + entry->parent->name,
                                  "corrupt_" + entry->name,
                                  entry->revision);
        } else {
            content = entry->data();
        }

        res.set_content(content, "application/octet-stream");
    });
}

void waitForUpdateComplete(HTTP::Client* cl, HTTPRepository* repo)
{
    SGTimeStamp start(SGTimeStamp::now());
    while (start.elapsedMSec() <  20000) {
        cl->update();

        repo->process();
        if (!repo->isDoingSync()) {
            return;
        }
        SGTimeStamp::sleepForMSec(15);
    }

    std::cerr << "timed out" << std::endl;
}

void runForTime(HTTP::Client *cl, HTTPRepository *repo, int msec = 15) {
  SGTimeStamp start(SGTimeStamp::now());
  while (start.elapsedMSec() < msec) {
      cl->update();
      repo->process();
      SGTimeStamp::sleepForMSec(1);
  }
}

void testBasicClone(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_basic");
    simgear::Dir pd(p);
    pd.removeChildren();

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->setRecheckTimeoutEnabled(false);
    repo->update();

    waitForUpdateComplete(cl, repo.get());

    verifyFileState(p, "fileA");
    verifyFileState(p, "dirA/subdirA/fileAAA");
    verifyFileState(p, "dirC/subdirA/subsubA/fileCAAA");
    verifyFileState(p, "dirA/subdirA/zeroByteFile");

    global_repo->findEntry("fileA")->revision++;
    global_repo->findEntry("dirB/subdirA/fileBAA")->revision++;
    global_repo->defineFile("dirC/fileCA"); // new file
    global_repo->findEntry("dirB/subdirA")->removeChild("fileBAB");
    global_repo->findEntry("dirA")->removeChild("subdirA"); // remove a dir

    repo->update();

    // verify deltas
    waitForUpdateComplete(cl, repo.get());

    verifyFileState(p, "fileA");
    verifyFileState(p, "dirC/fileCA");

    std::cout << "Passed test: basic clone and update" << std::endl;
}

void testUpdateNoChanges(HTTP::Client* cl)
{
	std::unique_ptr<HTTPRepository> repo;
	SGPath p(simgear::Dir::current().path());
	p.append("http_repo_basic"); // same as before
	(p / ".dirhash").remove();

	global_repo->clearRequestCounts();

	repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->setRecheckTimeoutEnabled(false);
    repo->update();

    waitForUpdateComplete(cl, repo.get());

	verifyFileState(p, "fileA");
	verifyFileState(p, "dirC/subdirA/subsubA/fileCAAA");

	verifyRequestCount("dirA", 0);
	verifyRequestCount("dirB", 0);
	verifyRequestCount("dirB/subdirA", 0);
	verifyRequestCount("dirB/subdirA/fileBAA", 0);
	verifyRequestCount("dirC", 0);
	verifyRequestCount("dirC/fileCA", 0);

	std::cout << "Passed test:no changes update" << std::endl;

}

void testModifyLocalFiles(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_modify_local_2");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    repo->setRecheckTimeoutEnabled(false);

    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirB/subdirA/fileBAA");

    SGPath modFile(p);
    modFile.append("dirB/subdirA/fileBAA");
    {
        sg_ofstream of(modFile, std::ios::out | std::ios::trunc);
        of << "complete nonsense";
        of.close();
    }

    global_repo->clearRequestCounts();
    repo->update();
    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirB/subdirA/fileBAA");
    verifyRequestCount("dirB", 0);
    verifyRequestCount("dirB/subdirA", 0);
    verifyRequestCount("dirB/subdirA/fileBAA", 1);

    std::cout << "Passed test: identify and fix locally modified files" << std::endl;
}


void testMergeExistingFileWithoutDownload(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_merge_existing");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));

    createFile(p, "dirC/fileCB", 4); // should match
    createFile(p, "dirC/fileCC", 3); // mismatch

    global_repo->defineFile("dirC/fileCB", 4);
    global_repo->defineFile("dirC/fileCC", 10);

    // new sub-tree
    createFile(p, "dirD/fileDA", 4);
    createFile(p, "dirD/subdirDA/fileDAA", 6);
    createFile(p, "dirD/subdirDB/fileDBA", 6);

    global_repo->defineFile("dirD/fileDA", 4);
    global_repo->defineFile("dirD/subdirDA/fileDAA", 6);
    global_repo->defineFile("dirD/subdirDB/fileDBA", 6);

    repo->update();
    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirC/fileCB");
    verifyFileState(p, "dirC/fileCC");
    verifyRequestCount("dirC/fileCB", 0);
    verifyRequestCount("dirC/fileCC", 1);

    verifyRequestCount("dirD/fileDA", 0);
    verifyRequestCount("dirD/subdirDA/fileDAA", 0);
    verifyRequestCount("dirD/subdirDB/fileDBA", 0);

    std::cout << "Passed test: merge existing files with matching hash" << std::endl;
}

void testLossOfLocalFiles(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_lose_local");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    repo->setRecheckTimeoutEnabled(false);

    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirB/subdirA/fileBAA");

    SGPath lostPath(p);
    lostPath.append("dirB/subdirA");
    simgear::Dir lpd(lostPath);
    lpd.remove(true);

    global_repo->clearRequestCounts();

    repo->update();
    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirB/subdirA/fileBAA");

    verifyRequestCount("dirB", 0);
    verifyRequestCount("dirB/subdirA", 1);
    verifyRequestCount("dirB/subdirA/fileBAC", 1);

    std::cout << "Passed test: lose and replace local files" << std::endl;
}

void testAbandonMissingFiles(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_missing_files");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    global_repo->defineFile("dirA/subdirE/fileAEA");
    global_repo->findEntry("dirA/subdirE/fileAEA")->setGetWillFail(true);

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    waitForUpdateComplete(cl, repo.get());
    if (repo->failure() != HTTPRepository::REPO_PARTIAL_UPDATE) {
        throw sg_exception("Bad result from missing files test");
    }

    global_repo->findEntry("dirA/subdirE/fileAEA")->setGetWillFail(false);
}

void testAbandonCorruptFiles(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_corrupt_files");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    global_repo->defineFile("dirB/subdirG/fileBGA");
    global_repo->findEntry("dirB/subdirG/fileBGA")->setReturnCorruptData(true);

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    waitForUpdateComplete(cl, repo.get());
    if (repo->failure() != HTTPRepository::REPO_PARTIAL_UPDATE) {
      std::cerr << "Got failure state:" << repo->failure() << std::endl;
      throw sg_exception("Bad result from corrupt files test");
    }

    auto failedFiles = repo->failures();
    if (failedFiles.size() != 1) {
      throw sg_exception("Bad result from corrupt files test");
    }

    if (failedFiles.front().path.utf8Str() != "dirB/subdirG/fileBGA") {
      throw sg_exception("Bad path from corrupt files test:" +
                         failedFiles.front().path.utf8Str());
    }

    repo.reset();
    if (cl->hasActiveRequests()) {
        cl->debugDumpRequests();
        throw sg_exception("Connection still has requests active");
    }

    std::cout << "Passed test: detect corrupted download" << std::endl;
}

void modifyBTree()
{
    std::cout << "Modifying sub-tree" << std::endl;

    global_repo->findEntry("dirB/subdirA/fileBAC")->revision++;
    global_repo->defineFile("dirB/subdirZ/fileBZA");
    global_repo->findEntry("dirB/subdirB/fileBBB")->revision++;
}

void testServerModifyDuringSync(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_server_modify_during_sync");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));

    global_repo->findEntry("dirA/fileAA")->accessCallback =
        [](const TestRepoEntry &r) {
          std::cout << "Modifying sub-tree" << std::endl;
          global_repo->findEntry("dirB/subdirA/fileBAC")->revision++;
          global_repo->defineFile("dirB/subdirZ/fileBZA");
          global_repo->findEntry("dirB/subdirB/fileBBB")->revision++;
        };

    repo->update();
    waitForUpdateComplete(cl, repo.get());

    global_repo->findEntry("dirA/fileAA")->accessCallback = AccessCallback{};

    if (repo->failure() != HTTPRepository::REPO_PARTIAL_UPDATE) {
      throw sg_exception("Bad result from modify during sync test");
    }

    std::cout << "Passed test modify server during sync" << std::endl;

}

void testDestroyDuringSync(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_destory_during_sync");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));

    repo->update();

    // would ideally spin slightly here

    repo.reset();

    if (cl->hasActiveRequests()) {
        throw sg_exception("destroy of repo didn't clean up requests");
    }

    std::cout << "Passed test destroy during sync" << std::endl;
}

void testCopyInstalledChildren(HTTP::Client* cl)
{
    std::unique_ptr<HTTPRepository> repo;
    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_copy_installed_children");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    // setup installation data
    SGPath p2(simgear::Dir::current().path());
    p2.append("http_repo_copy_installed_children_install");
    simgear::Dir pd2(p2);
    if (pd2.exists()) {
        pd2.removeChildren();
    } else {
        pd2.create(0700);
    }

    // fill in 'install' tree data
    createFile(p, "dirJ/fileJA", 2);
    createFile(p, "dirJ/fileJB", 3);
    createFile(p, "dirJ/fileJC", 1);

    global_repo->defineFile("dirJ/fileJA", 2);
    global_repo->defineFile("dirJ/fileJB", 3);
    global_repo->defineFile("dirJ/fileJC", 3); // newer
    global_repo->defineFile("dirJ/fileJD", 3); // not present in install

    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    repo.reset(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->setInstalledCopyPath(p2);
    repo->update();

    // verify correct files were downloaded, only dirs

    waitForUpdateComplete(cl, repo.get());
    verifyFileState(p, "dirJ/fileJA");
    verifyFileState(p, "dirJ/fileJB");
    verifyFileState(p, "dirJ/fileJC");
    verifyFileState(p, "dirJ/fileJD");

    verifyRequestCount("dirJ/fileJA", 0);
    verifyRequestCount("dirJ/fileJB", 0);
    verifyRequestCount("dirJ/fileJC", 1);
    verifyRequestCount("dirJ/fileJD", 1);

    std::cout << "passed Copy installed children" << std::endl;
}

void testRetryAfterSocketFailure(HTTP::Client *cl) {
  global_repo->clearRequestCounts();
  global_repo->clearFailFlags();

  std::unique_ptr<HTTPRepository> repo;
  SGPath p(simgear::Dir::current().path());
  p.append("http_repo_retry_after_socket_fail");
  simgear::Dir pd(p);
  if (pd.exists()) {
    pd.removeChildren();
  }

  repo.reset(new HTTPRepository(p, cl));
  repo->setBaseUrl(testServer.url("/repo"));

  int aaFailsRemaining = 2;
  int subdirBAFailsRemaining = 2;
  const std::string fileAA_url = testServer.url("/repo/dirA/fileAA");
  const std::string subdirBA_url = testServer.url("/repo/dirB/subdirA/dirindex.txt");

  TestApi::setResponseDoneCallback(
      cl, [&aaFailsRemaining, &subdirBAFailsRemaining, fileAA_url, subdirBA_url](int curlResult,
                                                                                 HTTP::Request_ptr req) {
          if (req->url() == fileAA_url) {
              if (aaFailsRemaining == 0)
                  return false;

              --aaFailsRemaining;
              TestApi::markRequestAsFailed(req, 56, "Simulated socket failure");
              return true;
          } else if (req->url() == subdirBA_url) {
              if (subdirBAFailsRemaining == 0)
                  return false;

              --subdirBAFailsRemaining;
              TestApi::markRequestAsFailed(req, 56, "Simulated socket failure");
              return true;
          } else {
              return false;
          }
      });

  repo->update();
  waitForUpdateComplete(cl, repo.get());

  if (repo->failure() != HTTPRepository::REPO_NO_ERROR) {
    throw sg_exception("Bad result from retry socket failure test");
  }

  verifyFileState(p, "dirA/fileAA");
  verifyFileState(p, "dirB/subdirA/fileBAA");
  verifyFileState(p, "dirB/subdirA/fileBAC");

  verifyRequestCount("dirA/fileAA", 3);
  verifyRequestCount("dirB/subdirA", 3);
  verifyRequestCount("dirB/subdirA/fileBAC", 1);
}

// Scenario 1: old server (serves .dirindex), new client code, fresh clone.
// The client falls back from the new name to the legacy name on the wire, but
// always persists the downloaded index under the new 'dirindex.txt' name.
void testLegacyServerFreshClone(HTTP::Client* cl)
{
    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_legacy_server_fresh");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    g_serverMode = DirIndexServerMode::LegacyStyle;

    std::unique_ptr<HTTPRepository> repo(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    waitForUpdateComplete(cl, repo.get());

    // Reset the server mode before any assertions that can throw, so that a
    // test failure here doesn't leave g_serverMode in LegacyStyle and corrupt
    // the remaining tests.
    g_serverMode = DirIndexServerMode::NewStyle;

    if (repo->failure() != HTTPRepository::REPO_NO_ERROR) {
        throw sg_exception("Legacy server fresh clone failed with error: " +
                           HTTPRepository::resultCodeAsString(repo->failure()));
    }

    verifyFileState(p, "fileA");
    verifyFileState(p, "dirB/subdirA/fileBAA");
    verifyFileState(p, "dirC/subdirA/subsubA/fileCAAA");

    // Even though the server only served .dirindex, the client must save the
    // index under the new name at all directory levels.
    verifyIndexFileName(p, "", true);
    verifyIndexFileName(p, "dirA", true);
    verifyIndexFileName(p, "dirB", true);
    verifyIndexFileName(p, "dirB/subdirA", true);
    verifyIndexFileName(p, "dirC", true);

    std::cout << "Passed test: legacy server fresh clone uses new local index file names" << std::endl;
}

// Scenario 2: existing local clone that has old-style '.dirindex' files.
// After an update in which some directories change, those directories have
// their index file migrated to the new name; unchanged directories keep the
// legacy name.
void testLegacyLocalFilesUpdate(HTTP::Client* cl)
{
    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_legacy_local_update");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    // Step 1: fresh clone with new-style server to populate the local tree.
    {
        std::unique_ptr<HTTPRepository> repo(new HTTPRepository(p, cl));
        repo->setBaseUrl(testServer.url("/repo"));
        repo->update();
        waitForUpdateComplete(cl, repo.get());

        if (repo->failure() != HTTPRepository::REPO_NO_ERROR) {
            throw sg_exception("Initial clone in legacy local files test failed");
        }
    }
    cl->clearAllConnections();

    // Step 2: simulate a clone that was last written by an old client by
    // renaming all index files to the legacy name and clearing hash caches.
    // Without clearing the caches the stale entries for 'dirindex.txt' would
    // make every directory look out-of-date regardless of actual content.
    convertToLegacyIndexFiles(p);

    verifyIndexFileName(p, "", false);
    verifyIndexFileName(p, "dirA", false);
    verifyIndexFileName(p, "dirB/subdirA", false);

    // Step 3: modify a subset of the server-side repo.
    global_repo->findEntry("dirB/subdirA/fileBAA")->revision++;
    global_repo->defineFile("dirC/fileCX");
    global_repo->clearRequestCounts();

    // Step 4: update using the legacy server.  The client first tries
    // 'dirindex.txt' (404), then falls back to '.dirindex' (200) for every
    // directory it actually fetches.  The downloaded content is always saved
    // under the new name.
    g_serverMode = DirIndexServerMode::LegacyStyle;

    {
        std::unique_ptr<HTTPRepository> repo(new HTTPRepository(p, cl));
        repo->setBaseUrl(testServer.url("/repo"));
        repo->update();
        waitForUpdateComplete(cl, repo.get());

        // Reset before any assertions that can throw.
        g_serverMode = DirIndexServerMode::NewStyle;

        if (repo->failure() != HTTPRepository::REPO_NO_ERROR) {
            throw sg_exception("Update in legacy local files test failed");
        }
    }

    // Clean up the repo entry added for this test before the assertions so it
    // also runs on failure paths where assertions throw.  Note: verifyFileState
    // reads from global_repo, so fileCX must still be present when we call it.
    // We verify it first, then clean up.
    verifyFileState(p, "dirB/subdirA/fileBAA");
    verifyFileState(p, "dirC/fileCX");

    // Directories whose content changed were re-fetched and must now have the
    // new index file name.
    verifyIndexFileName(p, "", true);             // root: dirB and dirC hashes changed
    verifyIndexFileName(p, "dirB", true);         // subdirA hash changed
    verifyIndexFileName(p, "dirB/subdirA", true); // fileBAA was bumped
    verifyIndexFileName(p, "dirC", true);         // fileCX was added

    // Directories that were not touched keep the legacy name (and must NOT
    // have had dirindex.txt written — verifyIndexFileName checks both sides
    // when expectNewName=false).
    verifyIndexFileName(p, "dirA", false);
    verifyIndexFileName(p, "dirB/subdirB", false);

    // Clean up the repo entry added for this test to avoid polluting later tests.
    global_repo->findEntry("dirC")->removeChild("fileCX");

    std::cout << "Passed test: update with legacy local index files migrates changed dirs to new name" << std::endl;
}

// Scenario 3: new server (serves dirindex.txt), fresh clone.  The happy path:
// index files must be stored under the new name at every level.
void testNewServerFreshClone(HTTP::Client* cl)
{
    global_repo->clearRequestCounts();
    global_repo->clearFailFlags();

    SGPath p(simgear::Dir::current().path());
    p.append("http_repo_new_server_fresh");
    simgear::Dir pd(p);
    if (pd.exists()) {
        pd.removeChildren();
    }

    // g_serverMode is already NewStyle
    std::unique_ptr<HTTPRepository> repo(new HTTPRepository(p, cl));
    repo->setBaseUrl(testServer.url("/repo"));
    repo->update();
    waitForUpdateComplete(cl, repo.get());

    if (repo->failure() != HTTPRepository::REPO_NO_ERROR) {
        throw sg_exception("New server fresh clone failed");
    }

    verifyFileState(p, "fileA");
    verifyFileState(p, "dirB/subdirA/fileBAA");
    verifyFileState(p, "dirC/subdirA/subsubA/fileCAAA");

    verifyIndexFileName(p, "", true);
    verifyIndexFileName(p, "dirA", true);
    verifyIndexFileName(p, "dirB", true);
    verifyIndexFileName(p, "dirB/subdirA", true);
    verifyIndexFileName(p, "dirC", true);

    std::cout << "Passed test: new server fresh clone uses new index file names" << std::endl;
}

void testPersistentSocketFailure(HTTP::Client *cl) {
  global_repo->clearRequestCounts();
  global_repo->clearFailFlags();

  std::unique_ptr<HTTPRepository> repo;
  SGPath p(simgear::Dir::current().path());
  p.append("http_repo_persistent_socket_fail");
  simgear::Dir pd(p);
  if (pd.exists()) {
    pd.removeChildren();
  }

  repo.reset(new HTTPRepository(p, cl));
  repo->setBaseUrl(testServer.url("/repo"));

  const std::string dirB_prefix = testServer.url("/repo/dirB");
  TestApi::setResponseDoneCallback(
      cl, [dirB_prefix](int curlResult, HTTP::Request_ptr req) {
          const auto url = req->url();
          if (url.find(dirB_prefix) == 0) {
              TestApi::markRequestAsFailed(req, 56, "Simulated socket failure");
              return true;
          }

          return false;
      });

  repo->update();
  waitForUpdateComplete(cl, repo.get());

  if (repo->failure() != HTTPRepository::REPO_PARTIAL_UPDATE) {
    throw sg_exception("Bad result from retry socket failure test");
  }

  verifyFileState(p, "dirA/fileAA");
  verifyRequestCount("dirA/fileAA", 1);

  verifyRequestCount("dirD/fileDA", 1);
  verifyRequestCount("dirD/subdirDA/fileDAA", 1);
  verifyRequestCount("dirD/subdirDB/fileDBA", 1);
}

int main(int argc, char* argv[])
{
  sglog().setLogLevels( SG_ALL, SG_INFO );

  setupRepoRoutes();
  testServer.start();

  HTTP::Client cl;
  cl.setMaxConnections(1);

    global_repo = new TestRepoEntry(NULL, "root", true);
    global_repo->defineFile("fileA");
    global_repo->defineFile("fileB");
    global_repo->defineFile("dirA/fileAA");
    global_repo->defineFile("dirA/fileAB");
    global_repo->defineFile("dirA/fileAC");
    global_repo->defineFile("dirA/subdirA/fileAAA");
    global_repo->defineFile("dirA/subdirA/fileAAB");
    global_repo->defineFile("dirA/subdirA/zeroByteFile");

    global_repo->defineFile("dirB/subdirA/fileBAA");
    global_repo->defineFile("dirB/subdirA/fileBAB");
    global_repo->defineFile("dirB/subdirA/fileBAC");
    global_repo->defineFile("dirB/subdirB/fileBBA");
    global_repo->defineFile("dirB/subdirB/fileBBB");
    global_repo->defineFile("dirC/subdirA/subsubA/fileCAAA");

    testBasicClone(&cl);
	testUpdateNoChanges(&cl);

    testModifyLocalFiles(&cl);

    testLossOfLocalFiles(&cl);

    testMergeExistingFileWithoutDownload(&cl);

    testAbandonMissingFiles(&cl);

    testAbandonCorruptFiles(&cl);

    cl.clearAllConnections();

    testLegacyServerFreshClone(&cl);
    testLegacyLocalFilesUpdate(&cl);
    testNewServerFreshClone(&cl);

    cl.clearAllConnections();

    testServerModifyDuringSync(&cl);
    testDestroyDuringSync(&cl);

    cl.clearAllConnections();

    testCopyInstalledChildren(&cl);

// test disabled since retry-on-socket-errors is currently disabled in
// HTTPRepository code.
#if 0
   testRetryAfterSocketFailure(&cl);
#endif
    testPersistentSocketFailure(&cl);

    std::cout << "all tests passed ok" << std::endl;
    return 0;
}
