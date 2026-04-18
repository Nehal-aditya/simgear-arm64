// SPDX-License-Identifier: LGPL-2.1-or-later
// SPDX-FileCopyrightText:  Torsten Dreyer

#include <simgear_config.h>

#include <algorithm>
#include <type_traits>

#include "DNSClient.hxx"
#include <ares.h>
#include <ctime>

#include <simgear/debug/logstream.hxx>
#include <string.h>

#if ARES_VERSION < 0x11A00
#include <sys/select.h>
#endif

namespace simgear {

namespace DNS {

#if ARES_VERSION < 0x11B00
#define ARES_CLASS_IN 1

#define ARES_REC_TYPE_NAPTR 35
#define ARES_REC_TYPE_SRV 33
#define ARES_REC_TYPE_TXT 16
#endif

// Compatibility breakage from c-ares commit 6475221a427394b6d2a3d3cb0b0abe18:
// the fourth argument of functions of type 'ares_callback' was changed from
// 'unsigned char*' to 'const unsigned char*'.
//
// TODO: use ARES_VERSION for this when it becomes possible. At the time of
// this writing, c-ares v1.34.6 uses 'unsigned char*'; more recent commits in
// the v1.34 branch use 'const unsigned char*', however v1.34.7 hasn't been
// released yet.
using cares_char_type =
    std::conditional<
        std::is_same_v<ares_callback,
                       void (*)(void*, int, int, unsigned char*, int)>,
        unsigned char,
        const unsigned char>::type;


class Client::ClientPrivate {
public:
    ClientPrivate(const std::string& nameserver)
    {
        if( instanceCounter++ == 0 ) {
            /* Initialize library */
            ares_library_init(ARES_LIB_INIT_ALL);
// Ares 1.23 introduces ares_threadsafety
#if ARES_VERSION >= 0x011700
            if (!ares_threadsafety()) {
                throw std::runtime_error("c-ares not compiled with thread support");
            }
#endif
        }
        struct ares_options options;
        int optmask = 0;

        memset(&options, 0, sizeof(options));
        // Ares 1.26 adds the event thread, but 1.27 adds ares_process
        // so 1.27 is our minimum to use the direct event thread
#if ARES_VERSION >= 0x11B00
        optmask |= ARES_OPT_EVENT_THREAD;
        options.evsys = ARES_EVSYS_DEFAULT;
#endif

        /* Initialize channel to run queries, a single channel can accept unlimited queries */
        if (ares_init_options(&channel, &options, optmask) != ARES_SUCCESS) {
            throw std::runtime_error("c-ares initialization issue");
        }
    }

    ~ClientPrivate()
    {
// Ares 1.27 adds this function
#if ARES_VERSION >= 0x11B00
        /* Wait until no more requests are left to be processed */
        ares_queue_wait_empty(channel, -1);
#endif
        /* Cleanup */
        ares_destroy(channel);

        if( --instanceCounter == 0 ) {
            ares_library_cleanup();
        }
    }

    void query( Request * request ) {
        ares_query(
            this->channel,
            request->getQueryDn().c_str(),
            ARES_CLASS_IN,
            request->getType(),
            callback,
            request);
    }

    static void callback(void* arg, int status, int timeouts, cares_char_type* abuf, int alen)
    {
        Request* r = static_cast<Request*>(arg);

        if (status != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "DNS query failed: " << ares_strerror(status) );
            r->setError(status);
        } else {
            // this is not a very oo´ish approach
            switch( r->getType() ) {
                case ARES_REC_TYPE_NAPTR:
                    parse_NAPTR(abuf, alen, static_cast< NAPTRRequest*>(arg));
                    break;
                case ARES_REC_TYPE_SRV:
                    parse_SRV(abuf, alen, static_cast<SRVRequest*>(arg));
                    break;
                case ARES_REC_TYPE_TXT:
                    parse_TXT(abuf, alen, static_cast<TXTRequest*>(arg));
                    break;
                default:
                    SG_LOG(SG_IO, SG_WARN, "unhandled DNS callback for type: " << r->getType() << " ignored." );
                    break;
            }
        }
        r->setComplete(true);
    }

    static void parse_NAPTR(cares_char_type* abuf, int alen, NAPTRRequest* record)
    {
        struct ares_naptr_reply* naptr_out;
        int result = ares_parse_naptr_reply(abuf, alen, &naptr_out);
        if (result != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "Failed to parse NAPTR reply: " << ares_strerror(result) );
            record->setComplete(true);
            return;
        }

        for (struct ares_naptr_reply* naptr = naptr_out; naptr != nullptr; naptr = naptr->next) {
            std::string naptrService(reinterpret_cast<char*> (naptr->service));
            if (!record->qservice.empty() && record->qservice != naptrService)
                continue;

            std::string naptrFlags(reinterpret_cast<char*>(naptr->flags));
            //TODO: case ignore and result flags may have more than one flag
            if (!record->qflags.empty() && record->qflags != naptrFlags)
                continue;

            NAPTRRequest::NAPTR_ptr n(new NAPTRRequest::NAPTR);
            record->entries.push_back(n);
            n->order = naptr->order;
            n->preference = naptr->preference;
            n->flags = naptrFlags;
            n->service = naptrService;
            n->regexp = reinterpret_cast<char*>(naptr->regexp);
            n->replacement = naptr->replacement;
        }
        std::sort(record->entries.begin(), record->entries.end(), [](const NAPTRRequest::NAPTR_ptr a, const NAPTRRequest::NAPTR_ptr b) {
            if (a->order > b->order) return false;
            if (a->order < b->order) return true;
            return a->preference < b->preference;
        });
        ares_free_data(naptr_out);
    }

    static void parse_SRV(cares_char_type* abuf, int alen, SRVRequest* record)
    {
        struct ares_srv_reply* srv_out;
        int result = ares_parse_srv_reply(abuf, alen, &srv_out);
        if (result != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "Failed to parse SRV reply: " << ares_strerror(result) );
            record->setComplete(true);
            return;
        }

        for (struct ares_srv_reply* srv = srv_out; srv != nullptr; srv = srv->next) {
            SRVRequest::SRV_ptr n(new SRVRequest::SRV);
            record->entries.push_back(n);
            n->port = srv->port;
            n->target = srv->host;
            n->priority = srv->priority;
            n->weight = srv->weight;
        }
        std::sort(record->entries.begin(), record->entries.end(), [](const SRVRequest::SRV_ptr a, const SRVRequest::SRV_ptr b) {
            if (a->priority > b->priority) return false;
            if (a->priority < b->priority) return true;
            return a->weight > b->weight;
        });
        ares_free_data(srv_out);
    }

    static void parse_TXT(cares_char_type* abuf, int alen, TXTRequest* record)
    {
        struct ares_txt_reply* txt_out;
        int result = ares_parse_txt_reply(abuf, alen, &txt_out);
        if (result != ARES_SUCCESS) {
            SG_LOG(SG_IO, SG_ALERT, "Failed to parse TXT reply: " << ares_strerror(result) );
            record->setComplete(true);
            return;
        }

        for (struct ares_txt_reply* txt = txt_out; txt != nullptr; txt = txt->next) {
            auto rawTxt = reinterpret_cast<char*>(txt->txt);
            if (!rawTxt) {
                continue;
            }

            const std::string _txt{rawTxt};
            record->entries.push_back(_txt);

            string_list tokens = simgear::strutils::split(_txt, "=", 1);
            if (tokens.size() == 2) {
                record->attributes[tokens[0]] = tokens[1];
            }

        }
        ares_free_data(txt_out);
    }

    ares_channel channel = NULL;

    static size_t instanceCounter;
};

size_t Client::ClientPrivate::instanceCounter = 0;

Request::Request(const std::string& dn) : _dn(dn),
                                          _type(-1),
                                          _complete(false),
                                          _timeout_secs(5),
                                          _start(0)
{
}

Request::~Request() = default;

void Request::cancel()
{
    _cancelled = true;
}

bool Request::isTimeout() const
{
    return (time(NULL) - _start) > _timeout_secs;
}

void Request::setError(int code)
{
    _errorCode = code;
}

bool Request::hasError() const
{
    return _errorCode != ARES_SUCCESS;
}

std::string Request::errorMessage() const
{
    return ares_strerror(_errorCode);
}

NAPTRRequest::NAPTRRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_NAPTR;
}

SRVRequest::SRVRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_SRV;
}

SRVRequest::SRVRequest(const std::string& dn, const std::string& service, const std::string& protocol) : Request(dn),
                                                                                                         _service(service),
                                                                                                         _protocol(protocol)
{
    _type = ARES_REC_TYPE_SRV;
}

void SRVRequest::submit( Client * client )
{
    _start = time(NULL);
}

std::string SRVRequest::getQueryDn() const
{
    std::string reply;
    if (!_service.empty())
        reply += '_' + _service + '.';
    if (!_protocol.empty())
        reply += '_' + _protocol + '.';
    reply += _dn;
    return reply;
}


TXTRequest::TXTRequest( const std::string & dn ) :
        Request(dn)
{
    _type = ARES_REC_TYPE_TXT;
}

void TXTRequest::submit( Client * client )
{
    _start = time(NULL);
}

void NAPTRRequest::submit( Client * client )
{
    _start = time(NULL);
}

Client::Client(const std::string& nameserver) : d(new ClientPrivate{nameserver})
{
}

Client::~Client()
{
}

void Client::makeRequest(const Request_ptr& r)
{
    r->submit(this);
    d->query( r );
}

void Client::update(int waitTimeout)
{
#if ARES_VERSION < 0x011B00
    // no event thread, manual updating
    fd_set read_fds, write_fds;

    FD_ZERO(&read_fds);
    FD_ZERO(&write_fds);
    int nfds = ares_fds(d->channel, &read_fds, &write_fds);
    if (nfds == 0) {
        // still need to ensure that timeouts fire
        ares_process(d->channel, nullptr, nullptr);
        return;
    }

    struct timeval tv{0, 0};
    select(nfds, &read_fds, &write_fds, NULL, &tv);
    ares_process(d->channel, &read_fds, &write_fds);
#endif
}

} // of namespace DNS

} // of namespace simgear
