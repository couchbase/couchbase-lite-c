//
// CBLLogSink_Internal.hh
//
// Copyright © 2025 Couchbase. All rights reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

#pragma once
#include "CBLLogSinks.h"
#include "Internal.hh"
#include "c4Log.h"

#include <algorithm>
#include <atomic>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cbl_internal::LogTag {
    /** Categories of data that can be tagged in log messages.
        The values are the same as LiteCore's C4LogTagFlags. */
    enum Category : uint8_t {
        kUserData   = 0x01,
        kSystemData = 0x02,
        kMetadata   = 0x04
    };

    /** The length of a tag name. Every tag name ("ud", "sd", "md") must have this length. */
    static constexpr size_t kTagNameLength = 2;

    /** The text of a value as it is written in a log or error message: inside the `<name>` and
        `</name>` tags if tagging is enabled for the category. Otherwise, and always in Community
        Edition, the value unchanged. Either way the text ends at the value's first NUL, where
        printing it with `%s` would stop.

        Create it with ud(), sd() or md() and use it as a temporary:

            CBL_Log(domain, level, "Invalid document ID '%s' used", LogTag::ud(docID).c_str());

        Short text is kept inside the object, so creating one doesn't allocate heap memory unless
        the text is longer than the internal buffer. */
    class TaggedValue {
    public:
        /** @param category  The category of the value, which decides whether it is tagged.
            @param name  The tag name. It must be a string literal of kTagNameLength characters;
                         a name of any other length doesn't compile.
            @param value  The value. It doesn't need to end with a NUL. */
        TaggedValue(Category category, const char (&name)[kTagNameLength + 1], fleece::slice value);

        // Not copyable, as _text may point to the object's own buffer.
        TaggedValue(const TaggedValue&) = delete;
        TaggedValue& operator=(const TaggedValue&) = delete;

        /** The text as a C string, for use within the same statement such as a `%s` argument.
            Nothing is copied.
            @warning  The pointer is valid only while this object exists. For a temporary, that is
                      until the end of the statement. To keep the text for longer, use str(). */
        const char* c_str() const   { return _text; }

        /** A copy of the text, for when it is returned, stored or joined to another string. */
        std::string str() const     { return _text; }

    private:
        // The length that the tags add to a value: "<name>" and "</name>"
        static constexpr size_t kTagsLength = 2 * kTagNameLength + 5;

        char        _buffer[128];   // Short text, including its ending NUL. No heap allocation.
        std::string _longText;      // Text that doesn't fit in _buffer. Otherwise empty.
        const char* _text;          // The text. Points to _buffer or to _longText's characters.
    };

    /** User data, such as document IDs, document content, query text and usernames. */
    inline TaggedValue ud(fleece::slice value) { return TaggedValue(kUserData, "ud", value); }

    /** System data: data about this device, such as file paths, IP addresses and OS details.
        There is no option to enable this tagging yet, so the value is unchanged. */
    inline TaggedValue sd(fleece::slice value) { return TaggedValue(kSystemData, "sd", value); }

    /** Metadata, such as database, scope, collection and index names and the host names of servers.
        There is no option to enable this tagging yet, so the value is unchanged. */
    inline TaggedValue md(fleece::slice value) { return TaggedValue(kMetadata, "md", value); }
}

class CBLLogSinks {
public:
    static void init();
    
    static void setConsoleLogSink(CBLConsoleLogSink consoleSink);
    
    static CBLConsoleLogSink consoleLogSink(void);
    
    static void setCustomLogSink(CBLCustomLogSink customSink);
    
    static CBLCustomLogSink customLogSink(void);

    static void setFileLogSink(CBLFileLogSink fileSink); // May throw
    
    static CBLFileLogSink fileLogSink(void);

#ifdef COUCHBASE_ENTERPRISE
    static void setTagging(CBLLogTags tags);

    static CBLLogTags tagging(void);
#endif
    
    static void log(CBLLogDomain domain, CBLLogLevel level, const char *msg);
    
    // For testing purpose
    static void reset(void);
    static void logWithC4Log(CBLLogDomain domain, CBLLogLevel level, const char *msg);
    
private:
    static CBLLogLevel _sDomainsLogLevel;
    static CBLLogLevel _sCallbackLogLevel;
    
    static CBLConsoleLogSink _sConsoleSink;
    static CBLCustomLogSink _sCustomSink;
    static CBLFileLogSink _sFileSink;
    static fleece::alloc_slice _sLogFileDir;
    
    static std::shared_mutex _sMutex;

    // Serializes all writes to std::cout/std::cerr across threads.
    // Two distinct benefits:
    // 1. Production: a log entry spans multiple << writes (timestamp, header, message);
    //    without a lock, concurrent threads interleave these into garbled output.
    // 2. Testing (Catch2): some reporters replace cout/cerr's rdbuf with a non-thread-safe
    //    std::ostringstream to capture output; concurrent writes without a lock cause
    //    heap corruption (e.g. ASan heap-use-after-free during buffer reallocation).
    // Note: Android logging uses __android_log_write (a syscall) and does not need this lock.
    static std::mutex _sStreamOutputMutex;
    
    static const std::vector<C4LogDomain>& c4LogDomains();
    static C4LogDomain toC4LogDomain(CBLLogDomain);
    
    static void setFileLogSinkNoLock(const CBLFileLogSink&);
    static void updateLogLevelsNoLock();
    
    static void c4LogCallback(C4LogDomain c4Domain, C4LogLevel c4Level, const char *msg, va_list args);
    static void logToConsoleLogSink(CBLConsoleLogSink&, CBLLogDomain, CBLLogLevel, const char *);
    static void logToCustomLogSink(CBLCustomLogSink&, CBLLogDomain, CBLLogLevel, const char *);
    
    static CBLLogDomain toCBLLogDomain(C4LogDomain);
    static std::string toLogDomainName(CBLLogDomain);
    static std::string toLogLevelName(CBLLogLevel);
};
