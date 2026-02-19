// Copyright (C) 2013  James Turner - zakalawe@mac.com
//
// This library is free software; you can redistribute it and/or
// modify it under the terms of the GNU Library General Public
// License as published by the Free Software Foundation; either
// version 2 of the License, or (at your option) any later version.
//
// This library is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
// Library General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
//

#include "simgear/debug/debug_types.h"
#include <simgear/package/Catalog.hxx>
#include <simgear_config.h>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>

#include <simgear/debug/logstream.hxx>
#include <simgear/props/props_io.hxx>
#include <simgear/io/HTTPRequest.hxx>
#include <simgear/io/HTTPClient.hxx>
#include <simgear/misc/sg_dir.hxx>
#include <simgear/io/iostreams/sgstream.hxx>
#include <simgear/structure/exception.hxx>
#include <simgear/package/Package.hxx>
#include <simgear/package/Root.hxx>
#include <simgear/package/Install.hxx>
#include <simgear/misc/strutils.hxx>

namespace simgear {

namespace pkg {

bool checkVersion(const std::string& aVersion, SGPropertyNode_ptr props)
{
    for (SGPropertyNode* v : props->getChildren("version")) {
        std::string s(v->getStringValue());
        if (strutils::compareVersionToWildcard(aVersion, s)) {
            return true;
        }
    }
    return false;
}

SGPropertyNode_ptr alternateForVersion(const std::string& aVersion, SGPropertyNode_ptr props)
{
    for (auto v : props->getChildren("alternate-version")) {
        for (auto versionSpec : v->getChildren("version")) {
            if (strutils::compareVersionToWildcard(aVersion, versionSpec->getStringValue())) {
                return v;
            }
        }
    }

    return {};
}

std::string redirectUrlForVersion(const std::string& aVersion, SGPropertyNode_ptr props)
{
    auto node = alternateForVersion(aVersion, props);
    if (node)
        return node->getStringValue("url");;

    return {};
}

///////////////////////////////////////////////////////////////////////////////

class Catalog::CatalogPrivate
{
public:
    Root* m_root = nullptr;
    SGPropertyNode_ptr m_props;
    SGPath m_installRoot;
    std::string m_url;
    string_list m_baseUrls; ///< alternate locations for this catalog, which relative URLs will be resolved against

    Delegate::StatusCode m_status = Delegate::FAIL_UNKNOWN;
    HTTP::Request_ptr m_refreshRequest;
    bool m_userEnabled = true;

    PackageList m_packages;
    time_t m_retrievedTime = 0;

    typedef std::map<std::string, Package*> PackageWeakMap;
    PackageWeakMap m_variantDict;

    function_list<Callback> m_statusCallbacks;

    CatalogRef m_migratedFrom;
};

///////////////////////////////////////////////////////////////////////////////

class Catalog::Downloader : public HTTP::Request
{
public:
    Downloader(CatalogRef aOwner, const std::string& aUrl) :
        HTTP::Request(aUrl),
        m_owner(aOwner)
    {
        // refreshing
        m_owner->changeStatus(Delegate::STATUS_IN_PROGRESS);
    }

protected:
    void gotBodyData(const char* s, int n) override
    {
        m_buffer += std::string(s, n);
    }

    void onDone() override
    {
        if (responseCode() != 200) {
            Delegate::StatusCode code = Delegate::FAIL_DOWNLOAD;
            SG_LOG(SG_GENERAL, SG_ALERT, "catalog download failure:" << m_owner->url()
                   << "\n\t" << responseCode());
            if (responseCode() == 404) {
                code = Delegate::FAIL_NOT_FOUND;
            }
            m_owner->refreshComplete(code);
            return;
        }

        SGPropertyNode_ptr props = new SGPropertyNode;

        try {
            readProperties(m_buffer.data(), m_buffer.size(), props);
            m_owner->parseProps(props);
        } catch (sg_exception& ) {
            SG_LOG(SG_GENERAL, SG_ALERT, "catalog parse failure:" << m_owner->url());
            m_owner->refreshComplete(Delegate::FAIL_EXTRACT);
            return;
        }

        std::string ver(m_owner->root()->applicationVersion());
        if (!checkVersion(ver, props)) {
            // check for a version redirect entry
            auto alt = alternateForVersion(ver, props);
            if (alt) {
                SG_LOG(SG_GENERAL, SG_INFO, "have alternate version of package at:"
                       << alt->getStringValue("url"));
                m_owner->processAlternate(alt);
            } else {
                SG_LOG(SG_GENERAL, SG_DEBUG, "downloaded catalog " << m_owner->url()
                       << ", but app version " << ver << " is not compatible");
                m_owner->refreshComplete(Delegate::FAIL_VERSION);
            }

            return;
        } // of version check failed

        // validate what we downloaded, in case it's now corrupted
        // (i.e someone uploaded bad XML data)
        if (!m_owner->validatePackages()) {
            m_owner->refreshComplete(Delegate::FAIL_VALIDATION);
            return;
        }

        // cache the catalog data, now we have a valid install root
        Dir d(m_owner->installRoot());
        SGPath p = d.file("catalog.xml");
        sg_ofstream f(p, std::ios::out | std::ios::trunc);
        const auto sz = m_buffer.size();
        f.write(m_buffer.data(), sz);
        f.close();

        if (f.fail()) {
            m_owner->refreshComplete(Delegate::FAIL_FILESYSTEM);
            return;
        }

        time(&m_owner->d->m_retrievedTime);
        m_owner->writeTimestamp();
        m_owner->refreshComplete(Delegate::STATUS_REFRESHED);
    }

    void onFail() override
    {
        const auto root = m_owner->root();
        if (!root->isOnline()) {
            // if we get a network failure, but we're offline, stay quiet
            m_owner->refreshComplete(Delegate::FAIL_OFFLINE);
            return;
        }

        // network level failure
        SG_LOG(SG_GENERAL, SG_WARN, "catalog network failure for:" << m_owner->url());
        m_owner->refreshComplete(Delegate::FAIL_DOWNLOAD);
    }
private:

    CatalogRef m_owner;
    std::string m_buffer;
};

//////////////////////////////////////////////////////////////////////////////

Catalog::Catalog(Root* aRoot) : d(new CatalogPrivate)
{
    d->m_root = aRoot;
}

Catalog::~Catalog() = default;

CatalogRef Catalog::createFromUrl(Root* aRoot, const std::string& aUrl)
{
    CatalogRef c = new Catalog(aRoot);
    c->d->m_url = aUrl;
    c->refresh();
    return c;
}

CatalogRef Catalog::createFromPath(Root* aRoot, const SGPath& aPath)
{
    const SGPath xml = aPath / "catalog.xml";
    if (!xml.exists()) {
        return nullptr;
    }

    SGPropertyNode_ptr props;
    try {
        props = new SGPropertyNode;
        readProperties(xml, props);
    } catch (sg_exception& ) {
        return nullptr;
    }

    bool versionCheckOk = checkVersion(aRoot->applicationVersion(), props);
    if (!versionCheckOk) {
        SG_LOG(SG_GENERAL, SG_INFO, "catalog at:" << aPath << " failed version check: app version: "
               << aRoot->applicationVersion());
        // keep the catalog but mark it as needing an update
    } else {
        SG_LOG(SG_GENERAL, SG_DEBUG, "creating catalog from:" << aPath);
    }

    // check for the marker file we write, to mark a catalog as disabled
    const SGPath disableMarkerFile = aPath / "_disabled_";

    CatalogRef c = new Catalog(aRoot);
    c->d->m_installRoot = aPath;

    if (disableMarkerFile.exists()) {
        c->d->m_userEnabled = false;
    }

    c->parseProps(props);
    c->parseTimestamp();

    if (!c->validatePackages()) {
        c->changeStatus(Delegate::FAIL_VALIDATION);
    } else if (!versionCheckOk) {
        c->changeStatus(Delegate::FAIL_VERSION);
    } else if (!c->isUserEnabled()) {
        c->changeStatus(Delegate::USER_DISABLED);
    } else {
        // parsed XML ok, mark status as valid
        c->changeStatus(Delegate::STATUS_SUCCESS);
    }

    return c;
}

bool Catalog::validatePackages() const
{
    for (auto pack : packages()) {
        if (!pack->validate()) {
            SG_LOG(SG_GENERAL, SG_WARN, "Catalog " << id() << " failed validation due to invalid package:" << pack->id());
            return false;
        }
    }

    return true;
}

bool Catalog::uninstall()
{
    bool ok;
    bool atLeastOneFailure = false;

    try {
        // clean uninstall of each aircraft / package in turn. This is
        // slightly overkill since we then nuke the entire catalog
        // directory anyway
        for (PackageRef p : installedPackages()) {
            ok = p->existingInstall()->uninstall();
            if (!ok) {
                SG_LOG(SG_GENERAL, SG_WARN, "uninstall of package " <<
                    p->id() << " failed");
                // continue trying other packages, bailing out here
                // gains us nothing
                atLeastOneFailure = true;
            }
        }
    } catch (sg_exception& e) {
        SG_LOG(SG_GENERAL, SG_WARN, "uninstall of catalog failed " << e.getMessage() << ", will clean-up directory");
        atLeastOneFailure = true;
    }

    ok = removeDirectory();
    if (!ok) {
        atLeastOneFailure = true;
    }

    changeStatus(atLeastOneFailure ? Delegate::FAIL_FILESYSTEM
                                   : Delegate::STATUS_SUCCESS);
    return ok;
}

bool Catalog::removeDirectory()
{
    Dir ourDir(d->m_installRoot);
    if (!ourDir.exists())
        return true;

    return ourDir.remove(true /* recursive */);
}

PackageList
Catalog::packages(Type ty) const
{
    if (ty == AnyPackageType)
        return d->m_packages;

    PackageList r;
    std::copy_if(d->m_packages.begin(), d->m_packages.end(),
                 std::back_inserter(r),
                 [ty](const PackageRef& p) {
                     return p->type() == ty;
                 });
    return r;
}

PackageList
Catalog::packagesMatching(const SGPropertyNode* aFilter) const
{
    PackageList r;
    std::copy_if(d->m_packages.begin(), d->m_packages.end(),
                 std::back_inserter(r),
                 [aFilter](const PackageRef& p) {
                     return p->matches(aFilter);
                 });
    return r;
}

PackageList
Catalog::packagesNeedingUpdate() const
{
    PackageList r;
    std::copy_if(d->m_packages.begin(), d->m_packages.end(),
                 std::back_inserter(r),
                 [](const PackageRef& p) {
                     return p->isInstalled() && p->install()->hasUpdate();
                 });
    return r;
}

PackageList
Catalog::installedPackages(Type ty) const
{
  PackageList r;
  std::copy_if(d->m_packages.begin(), d->m_packages.end(),
               std::back_inserter(r),
               [ty](const PackageRef& p) {
                   if (ty != AnyPackageType && (p->type() != ty))
                       return false;
                   return p->isInstalled();
               });
  return r;
}

void Catalog::refresh()
{
    if (d->m_refreshRequest.valid()) {
        // refresh in progress
        return;
    }

    if (!d->m_root->isOnline()) {
        SG_LOG(SG_NETWORK, SG_INFO, "Catalog refresh skipped in offline mode.");
        return;
    }

    Downloader* dl = new Downloader(this, url());
    d->m_refreshRequest = dl;
    // will update status to IN_PROGRESS
    d->m_root->makeHTTPRequest(dl);
}

void Catalog::parseProps(const SGPropertyNode* aProps)
{
    // copy everything except package children?
    d->m_props = new SGPropertyNode;

    d->m_variantDict.clear(); // will rebuild during parse
    std::set<PackageRef> orphans;
    orphans.insert(d->m_packages.begin(), d->m_packages.end());

    const int nChildren = aProps->nChildren();
    for (int i = 0; i < nChildren; i++) {
        const SGPropertyNode* pkgProps = aProps->getChild(i);
        if (pkgProps->getNameString() == "package") {
            // can't use getPackageById here because the variant dict isn't
            // built yet. Instead we need to look at m_packages directly.

            auto pit = std::find_if(d->m_packages.begin(), d->m_packages.end(),
                                    [id = pkgProps->getStringValue("id")](const PackageRef& ref) {
                                        return ref->id() == id;
                                    });
            PackageRef p;
            if (pit != d->m_packages.end()) {
                p = *pit;
                // existing package
                p->updateFromProps(pkgProps);
                orphans.erase(p); // not an orphan
            } else {
                // new package
                p = new Package(pkgProps, this);
                d->m_packages.push_back(p);
            }

            string_list vars(p->variants());
            for (const auto& v : p->variants()) {
                d->m_variantDict[v] = p.ptr();
            }
        } else {
            SGPropertyNode* c = d->m_props->getChild(pkgProps->getNameString(), pkgProps->getIndex(), true);
            copyProperties(pkgProps, c);
        }
    } // of children iteration

    if (!orphans.empty()) {
        for (auto orphan : orphans) {
            SG_LOG(SG_GENERAL, SG_WARN, "\torphan package:" << orphan->qualifiedId());
            auto pit = std::find(d->m_packages.begin(), d->m_packages.end(), orphan);
            assert(pit != d->m_packages.end());
            d->m_packages.erase(pit);
        }
    }

    if (!d->m_url.empty()) {
        if (d->m_url != d->m_props->getStringValue("url")) {
            // this effectively allows packages to migrate to new locations,
            // although if we're going to rely on that feature we should
            // maybe formalize it!
            SG_LOG(SG_GENERAL, SG_WARN, "package downloaded from:" << d->m_url << " is now at: " << d->m_props->getStringValue("url"));
        }
    }

    d->m_url = d->m_props->getStringValue("url");
    for (auto c : d->m_props->getChildren("base-url")) {
        auto mu = c->getStringValue();
        // normalize the URL to end with a slash
        if (!strutils::ends_with(mu, "/")) {
            mu += "/";
        }
        d->m_baseUrls.push_back(mu);
    }

    if (d->m_installRoot.isNull()) {
        d->m_installRoot = d->m_root->path();
        d->m_installRoot.append(id());

        Dir od(d->m_installRoot);
        od.create(0755);
    }
}

PackageRef Catalog::getPackageById(const std::string& aId) const
{
    // search the variant dict here, so looking up aircraft variants
    // works as expected.
    auto it = d->m_variantDict.find(aId);
    if (it == d->m_variantDict.end())
        return PackageRef();

    return it->second;
}

PackageRef Catalog::getPackageByPath(const std::string& aPath) const
{
    auto it = std::find_if(d->m_packages.begin(), d->m_packages.end(),
                           [aPath](const PackageRef& ref) {
                               return ref->dirName() == aPath;
                           });
    if (it != d->m_packages.end()) {
        return *it;
    }

    return {};
}

Root* Catalog::root() const
{
    return d->m_root;
}

SGPath Catalog::installRoot() const
{
    return d->m_installRoot;
}

std::string Catalog::id() const
{
    return d->m_props->getStringValue("id");
}

std::string Catalog::url() const
{
    return d->m_url;
}

string_list Catalog::baseUrls() const
{
    return d->m_baseUrls;
}

string_list Catalog::resolveUrl(const std::string& relativeUrl) const
{
    // take a copy to avoid double-slashes.
    auto u = relativeUrl;
    if (simgear::strutils::starts_with(u, "/")) {
        u.erase(0, 1);
    }

    string_list r;
    for (const auto& base : d->m_baseUrls) {
        r.push_back(base + u);
    }
    return r;
}


void Catalog::setUrl(const std::string &url)
{
    d->m_url = url;
    if (d->m_status == Delegate::FAIL_NOT_FOUND) {
        d->m_status = Delegate::FAIL_UNKNOWN;
    }
}

std::string Catalog::name() const
{
    return getLocalisedString(d->m_props, "name");
}

std::string Catalog::description() const
{
    return getLocalisedString(d->m_props, "description");
}

SGPropertyNode* Catalog::properties() const
{
    return d->m_props.ptr();
}

void Catalog::parseTimestamp()
{
    SGPath timestampFile = d->m_installRoot;
    timestampFile.append(".timestamp");
    sg_ifstream f(timestampFile, std::ios::in);
    f >> d->m_retrievedTime;
}

void Catalog::writeTimestamp()
{
    SGPath timestampFile = d->m_installRoot;
    timestampFile.append(".timestamp");
    sg_ofstream f(timestampFile, std::ios::out | std::ios::trunc);
    f << d->m_retrievedTime << std::endl;
}

unsigned int Catalog::ageInSeconds() const
{
    time_t now;
    time(&now);
    int diff = ::difftime(now, d->m_retrievedTime);
    return (diff < 0) ? 0 : diff;
}

bool Catalog::needsRefresh() const
{
    // always refresh in these cases
    if ((d->m_status == Delegate::FAIL_VERSION) || (d->m_status == Delegate::FAIL_DOWNLOAD)) {
        return true;
    }

    unsigned int maxAge = d->m_props->getIntValue("max-age-sec", d->m_root->maxAgeSeconds());
    return (ageInSeconds() > maxAge);
}

std::string Catalog::getLocalisedString(const SGPropertyNode* aRoot, const char* aName) const
{
    if (!aRoot) {
        return std::string();
    }

    if (aRoot->hasChild(d->m_root->getLocale())) {
        const SGPropertyNode* localeRoot = aRoot->getChild(d->m_root->getLocale());
        if (localeRoot->hasChild(aName)) {
            return localeRoot->getStringValue(aName);
        }
    }

    return aRoot->getStringValue(aName);
}

void Catalog::refreshComplete(Delegate::StatusCode aReason)
{
    d->m_refreshRequest.reset();
    changeStatus(aReason);
}

void Catalog::changeStatus(Delegate::StatusCode newStatus)
{
    if (d->m_status == newStatus) {
        return;
    }

    d->m_status = newStatus;
    d->m_root->catalogRefreshStatus(this, newStatus);
    d->m_statusCallbacks(this);
}

void Catalog::addStatusCallback(const Callback& cb)
{
    d->m_statusCallbacks.push_back(cb);
}

Delegate::StatusCode Catalog::status() const
{
    return d->m_status;
}

bool Catalog::isEnabled() const
{
    if (!d->m_userEnabled)
        return false;

    switch (d->m_status) {
    case Delegate::STATUS_SUCCESS:
    case Delegate::STATUS_REFRESHED:
    case Delegate::STATUS_IN_PROGRESS:
    // this is important so we can use Catalog aircraft in offline mode
    case Delegate::FAIL_DOWNLOAD:
        return true;
    default:
        return false;
    }
}

bool Catalog::isUserEnabled() const
{
    return d->m_userEnabled;
}

void Catalog::setUserEnabled(bool b)
{
    if (d->m_userEnabled == b)
        return;

    d->m_userEnabled = b;
    SGPath disableMarkerFile = installRoot() / "_disabled_";

    if (d->m_userEnabled == false) {
        sg_ofstream of(disableMarkerFile, std::ios::trunc | std::ios::out);
        of << "1" << std::flush; // touch the file
        of.close();
    } else {
        if (disableMarkerFile.exists()) {
            const bool ok = disableMarkerFile.remove();
            if (!ok) {
                SG_LOG(SG_IO, SG_WARN, "Failed to remove catalog-disable marker file:" << disableMarkerFile);
            }
        }
    }

    Delegate::StatusCode effectiveStatus = d->m_status;
    if ((d->m_status == Delegate::STATUS_SUCCESS) && !d->m_userEnabled) {
        effectiveStatus = Delegate::USER_DISABLED;
    }

    d->m_root->catalogRefreshStatus(this, effectiveStatus);
}

void Catalog::processAlternate(SGPropertyNode_ptr alt)
{
    d->m_refreshRequest.reset();
    std::string altId = alt->getStringValue("id");
    std::string altUrl = alt->getStringValue("url");

    CatalogRef existing;
    if (!altId.empty()) {
        existing = root()->getCatalogById(altId);
    } else {
        existing = root()->getCatalogByUrl(altUrl);
    }

    if (existing && (existing != this)) {
        // we already have the alternate, so just go quiet here
        changeStatus(Delegate::FAIL_VERSION);
        return;
    }

    // we have an alternate ID, and it's different from our ID, so let's
    // define a new catalog
    if (!altId.empty()) {
      // don't auto-re-add Catalogs the user has explicitly removed, that would
      // suck
      const auto removedByUser = root()->explicitlyRemovedCatalogs();
      auto it = std::find(removedByUser.begin(), removedByUser.end(), altId);
      if (it != removedByUser.end()) {
        changeStatus(Delegate::FAIL_VERSION);
        return;
      }

      SG_LOG(SG_GENERAL, SG_INFO,
             "Adding new catalog:" << altId << " as version alternate for "
                                   << id());
      // new catalog being added
      auto newCat = createFromUrl(root(), altUrl);

      bool didRun = false;
      newCat->d->m_migratedFrom = this;

      auto migratePackagesCb = [didRun](Catalog *c) mutable {
        // removing callbacks is awkward, so use this
        // flag to only run once. (and hence, we need to be mutable)
        if (didRun)
          return;

        if (c->status() == Delegate::STATUS_REFRESHED) {
          didRun = true;

          string_list existing;
          for (const auto &pack : c->migratedFrom()->installedPackages()) {
            existing.push_back(pack->id());
          }

          const int count = c->markPackagesForInstallation(existing);
          SG_LOG(
              SG_GENERAL, SG_INFO,
              "Marked " << count
                        << " packages from previous catalog for installation");
        }
      };

      newCat->addStatusCallback(migratePackagesCb);
      // and we can go idle now
      changeStatus(Delegate::FAIL_VERSION);
      return;
    }

    SG_LOG(SG_GENERAL, SG_INFO, "Migrating catalog " << id() << " to new URL:" << altUrl);
    setUrl(altUrl);
    d->m_refreshRequest = new Downloader(this, altUrl);
    root()->makeHTTPRequest(d->m_refreshRequest);
}

int Catalog::markPackagesForInstallation(const string_list &packageIds) {
  int result = 0;

  for (const auto &id : packageIds) {
    auto ourPkg = getPackageById(id);
    if (!ourPkg)
      continue;

    auto existing = ourPkg->existingInstall();
    if (!existing) {
      ourPkg->markForInstall();
      ++result;
    }
  } // of outer package ID candidates iteration

  return result;
}

CatalogRef Catalog::migratedFrom() const
{
    return d->m_migratedFrom;
}

PackageList Catalog::packagesProviding(const Type inferredType, const std::string& directory, const std::string& subpath) const
{
    PackageList p;
    copy_if(d->m_packages.begin(), d->m_packages.end(), std::back_inserter(p),
            [inferredType, &directory, &subpath](const PackageRef& pkg) {
                // if we detected a package type, it needs to match, so the resulting
                // path matches as well
                if (inferredType != AnyPackageType) {
                    if (inferredType != pkg->type()) {
                        return false;
                    }
                }

                if (directory != pkg->dirName())
                    return false;

                if (subpath.empty()) {
                    return true; // we're done, success
                }

                return pkg->doesProvidePath(subpath);
            });
    return p;
}


} // of namespace pkg

} // of namespace simgear
