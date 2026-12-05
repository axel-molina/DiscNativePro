#include "FfmpegLocator.h"
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstdio>
#include <vector>
#include <map>
#include <mutex>
#include <thread>

#if ! JUCE_WINDOWS
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace FfmpegLocator
{
namespace
{
// Snapshot from the message thread; workers must not touch LanguageManager's mutable state.
thread_local bool useSpanishErrors = false;

juce::Result fail(const char* es, const char* en)
{
    return juce::Result::fail(juce::String::fromUTF8(useSpanishErrors ? es : en));
}

struct CheckedFile
{
    juce::int64 size;
    juce::Time modified;
    bool usable;
};

std::mutex checksMutex, installationMutex;
std::map<juce::String, CheckedFile> checks;

bool nativeExecutable(const juce::File& file)
{
    if (!file.existsAsFile())
        return false;
   #if ! JUCE_WINDOWS
    if (::access(file.getFullPathName().toRawUTF8(), X_OK) != 0)
        return false;
   #endif
    std::array<unsigned char, 20> header {};
    juce::FileInputStream input(file);
    if (input.read(header.data(), (int) header.size()) != (int) header.size())
        return false;
   #if JUCE_LINUX
    if (header[0] != 0x7f || header[1] != 'E' || header[2] != 'L' || header[3] != 'F'
        || header[4] != 2 || header[5] != 1)
        return false;
    const int machine = header[18] | (header[19] << 8);
    #if defined(__x86_64__)
    return machine == 62;
    #elif defined(__aarch64__)
    return machine == 183;
    #else
    return false;
    #endif
   #elif JUCE_MAC
    return (header[0] == 0xcf && header[1] == 0xfa && header[2] == 0xed && header[3] == 0xfe)
        || (header[0] == 0xca && header[1] == 0xfe && header[2] == 0xba
            && (header[3] == 0xbe || header[3] == 0xbf));
   #else
    return header[0] == 'M' && header[1] == 'Z';
   #endif
}

juce::Array<juce::File> pathCandidates(const juce::String& name)
{
    juce::Array<juce::File> files;
   #if JUCE_WINDOWS
    const auto separator = ";";
   #else
    const auto separator = ":";
   #endif
    for (const auto& path : juce::StringArray::fromTokens(juce::SystemStats::getEnvironmentVariable("PATH", ""), separator, "\""))
        if (juce::File::isAbsolutePath(path))
            files.addIfNotAlreadyThere(juce::File(path).getChildFile(name));
    return files;
}

juce::Array<juce::File> candidates()
{
    juce::Array<juce::File> files;
    files.add(getInstallTargetFile());
   #if JUCE_MAC
    const auto exe = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
    files.add(exe.getParentDirectory().getParentDirectory().getChildFile("Resources/ffmpeg"));
    files.add(juce::File("/opt/homebrew/bin/ffmpeg"));
    files.add(juce::File("/usr/local/bin/ffmpeg"));
   #endif
   #if JUCE_WINDOWS
    const auto name = "ffmpeg.exe";
   #else
    const auto name = "ffmpeg";
   #endif
    for (const auto& file : pathCandidates(name))
        files.addIfNotAlreadyThere(file);
   #if JUCE_LINUX
    files.addIfNotAlreadyThere(juce::File("/usr/local/bin/ffmpeg"));
    files.addIfNotAlreadyThere(juce::File("/usr/bin/ffmpeg"));
   #endif
    return files;
}

juce::Result run(const juce::StringArray& arguments, juce::String& output, int timeoutMs = 5000)
{
    juce::ChildProcess process;
    if (!process.start(arguments))
        return fail("No se pudo iniciar el proceso.", "Could not start the process.");
    // These commands have bounded output; do not read a running process's blocking pipe.
    if (!process.waitForProcessToFinish(timeoutMs))
    {
        process.kill();
        return fail("El proceso excedió el tiempo límite.", "The process timed out.");
    }
    output = process.readAllProcessOutput();
    if (process.getExitCode() != 0)
        return fail("El proceso terminó con error.", "The process failed.");
    return juce::Result::ok();
}

juce::Result validate(const juce::File& file)
{
    if (!nativeExecutable(file))
        return fail("ffmpeg no es un ejecutable compatible o no tiene permiso de ejecución.",
                    "ffmpeg is not a compatible executable or lacks execute permission.");
    const auto path = file.getFullPathName();
    juce::String output;
    auto result = run({ path, "-version" }, output);
    if (result.failed())
        return result;
    if (!output.startsWith("ffmpeg version "))
        return fail("El ejecutable no se identifica como ffmpeg.", "The executable does not identify itself as ffmpeg.");
    for (const auto& capability : { std::pair<const char*, const char*> { "encoder=aac", "Encoder aac" },
                                   { "muxer=flv", "Muxer flv" } })
    {
        result = run({ path, "-hide_banner", "-h", capability.first }, output);
        if (result.failed())
            return result;
        if (!output.contains(capability.second))
            return fail("ffmpeg no incluye AAC y FLV.", "ffmpeg does not include AAC and FLV.");
    }
    result = run({ path, "-hide_banner", "-protocols" }, output);
    if (result.failed())
        return result;
    auto protocols = juce::StringArray::fromLines(output.fromFirstOccurrenceOf("Output:", false, false));
    protocols.trim();
    if (!protocols.contains("rtmp") || !protocols.contains("rtmps"))
        return fail("ffmpeg no incluye salida RTMP/RTMPS.", "ffmpeg does not include RTMP/RTMPS output.");
    return juce::Result::ok();
}

#if JUCE_LINUX || JUCE_MAC
juce::Result download(juce::String address, const juce::File& target)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(180);
    for (int redirects = 0; redirects <= 5; ++redirects)
    {
        if (!address.startsWithIgnoreCase("https://"))
            return fail("Se rechazó una redirección sin HTTPS.", "A non-HTTPS redirect was rejected.");
        juce::WebInputStream input(juce::URL(address), false);
        input.withConnectionTimeout(15000).withNumRedirectsToFollow(0);
        std::mutex mutex;
        std::condition_variable finished;
        bool done = false;
        std::thread watchdog([&] {
            std::unique_lock<std::mutex> lock(mutex);
            if (!finished.wait_until(lock, deadline, [&] { return done; }))
                input.cancel();
        });
        juce::String redirect;
        const auto result = [&]() -> juce::Result {
            if (!input.connect(nullptr))
                return fail("No se pudo descargar ffmpeg (red o tiempo límite).", "Could not download ffmpeg (network or timeout).");
            const int status = input.getStatusCode();
            if (status >= 300 && status < 400)
            {
                const auto headers = input.getResponseHeaders();
                for (int i = 0; i < headers.size(); ++i)
                    if (headers.getAllKeys()[i].equalsIgnoreCase("Location"))
                        redirect = headers.getAllValues()[i];
                return redirect.isNotEmpty() ? juce::Result::ok()
                    : fail("Redirección de descarga inválida.", "Invalid download redirect.");
            }
            if (status != 200)
                return juce::Result::fail("HTTP " + juce::String(status));
            juce::FileOutputStream output(target);
            if (output.failedToOpen())
                return fail("Sin permiso para escribir la descarga.", "Cannot write the download.");
            std::array<char, 65536> buffer;
            juce::int64 total = 0;
            while (!input.isExhausted() && !input.isError())
            {
                const int count = input.read(buffer.data(), (int) buffer.size());
                if (count <= 0)
                    break;
                total += count;
                if (total > 100 * 1024 * 1024)
                    return fail("La descarga supera el tamaño permitido.", "Download exceeds the size limit.");
                if (!output.write(buffer.data(), (size_t) count))
                    return fail("No se pudo guardar la descarga.", "Could not save the download.");
            }
            output.flush();
            if (input.isError() || total == 0 || std::chrono::steady_clock::now() >= deadline
                || (input.getTotalLength() >= 0 && total != input.getTotalLength()) || output.getStatus().failed())
                return fail("Descarga incompleta o tiempo límite excedido.", "Incomplete download or timeout.");
            return juce::Result::ok();
        }();
        {
            const std::lock_guard<std::mutex> lock(mutex);
            done = true;
        }
        finished.notify_one();
        watchdog.join();
        if (result.failed() || redirect.isEmpty())
            return result;
        address = redirect;
    }
    return fail("Demasiadas redirecciones al descargar.", "Too many download redirects.");
}
#endif
}

juce::File getInstallTargetFile()
{
    auto userAppDir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    return userAppDir.getChildFile("Application Support/DiscNativePro/bin/ffmpeg");
   #elif JUCE_WINDOWS
    return userAppDir.getChildFile("DiscNativePro/bin/ffmpeg.exe");
   #else
    return userAppDir.getChildFile("DiscNativePro/bin/ffmpeg");
   #endif
}

juce::File locateFfmpeg()
{
    juce::File unchecked;
    const std::lock_guard<std::mutex> lock(checksMutex);
    for (const auto& file : candidates())
    {
        if (!nativeExecutable(file))
            continue;
        const auto found = checks.find(file.getFullPathName());
        if (found != checks.end() && found->second.size == file.getSize()
            && found->second.modified == file.getLastModificationTime())
        {
            if (found->second.usable)
                return file;
        }
        else if (unchecked == juce::File())
            unchecked = file;
    }
    return unchecked;
}

juce::Result checkInstallation(juce::File& executable, bool spanishErrors)
{
    useSpanishErrors = spanishErrors;
    executable = juce::File();
    auto result = fail("No se encontró un ffmpeg utilizable.", "No usable ffmpeg was found.");
    for (const auto& file : candidates())
    {
        if (!file.existsAsFile())
            continue;
        result = validate(file);
        {
            const std::lock_guard<std::mutex> lock(checksMutex);
            checks[file.getFullPathName()] = { file.getSize(), file.getLastModificationTime(), result.wasOk() };
        }
        if (result.wasOk())
        {
            executable = file;
            return result;
        }
    }
    return result;
}

juce::Result ensureInstalled(bool spanishErrors)
{
    useSpanishErrors = spanishErrors;
    std::unique_lock<std::mutex> lock(installationMutex, std::try_to_lock);
    if (!lock.owns_lock())
        return fail("Ya hay una instalación en curso.", "An installation is already in progress.");
    juce::File existing;
    if (checkInstallation(existing, spanishErrors).wasOk())
        return juce::Result::ok();

   #if JUCE_LINUX || JUCE_MAC
    #if JUCE_LINUX && ! defined(__x86_64__)
    return fail("La descarga requiere Linux x86_64; instala ffmpeg con el gestor de tu distribución.",
                "Download requires Linux x86_64; install ffmpeg using your distribution's package manager.");
    #endif
    const auto target = getInstallTargetFile();
    if (target.getParentDirectory().createDirectory().failed())
        return fail("No se pudo crear el directorio de ffmpeg.", "Could not create the ffmpeg directory.");
    juce::String stagingPath = target.getParentDirectory().getChildFile(".ffmpeg-XXXXXX").getFullPathName();
    std::vector<char> name(stagingPath.toRawUTF8(), stagingPath.toRawUTF8() + stagingPath.getNumBytesAsUTF8() + 1);
    const auto* created = ::mkdtemp(name.data());
    if (created == nullptr)
        return fail("No se pudo crear un directorio temporal privado.", "Could not create a private temporary directory.");
    const juce::File staging(created);
    struct Cleanup
    {
        juce::File directory;
        ~Cleanup() { directory.deleteRecursively(); }
    } cleanup { staging };
    juce::File binary;
    juce::Result result = juce::Result::ok();
   #if JUCE_LINUX
    auto tool = [](const juce::String& command) {
        for (const auto& file : pathCandidates(command))
            if (file.existsAsFile() && ::access(file.getFullPathName().toRawUTF8(), X_OK) == 0)
                return file;
        return juce::File();
    };
    const auto tar = tool("tar");
    if (tar == juce::File() || tool("xz") == juce::File() || tool("sha256sum") == juce::File())
        return fail("Faltan tar, xz o sha256sum (Debian/Ubuntu: tar xz-utils coreutils).",
                    "Missing tar, xz or sha256sum (Debian/Ubuntu: tar xz-utils coreutils).");
    const juce::String root = "ffmpeg-n8.1.3-1018-g945159fc5b-linux64-lgpl-8.1";
    const auto archive = staging.getChildFile("ffmpeg.tar.xz");
    const juce::String url = "https://github.com/FFmpeg-Builds/FFmpeg-Builds/releases/download/autobuild-2026-11-30-12-45/" + root + ".tar.xz";
    result = download(url, archive);
    if (result.failed())
        return result;
    juce::String output;
    result = run({ tool("sha256sum").getFullPathName(), archive.getFullPathName() }, output, 15000);
    if (result.failed())
        return result;
    if (output.substring(0, 64) != "254dbd9798cfd2248168239121a3385f06c6d41919051ebe11a5317c2ac2af5e")
        return fail("SHA-256 incorrecto: no se ejecutó la descarga.", "SHA-256 mismatch: download was not executed.");
    const auto entry = root + "/bin/ffmpeg";
    const auto license = root + "/LICENSE.txt";
    result = run({ tar.getFullPathName(), "-tJvf", archive.getFullPathName(), "--", entry, license }, output, 30000);
    if (result.failed())
        return fail("No se pudo inspeccionar el paquete ffmpeg.", "Could not inspect the ffmpeg package.");
    auto lines = juce::StringArray::fromLines(output);
    lines.removeEmptyStrings();
    if (lines.size() != 2 || !lines[0].startsWithChar('-') || !lines[1].startsWithChar('-'))
        return fail("El paquete contiene entradas inesperadas.", "The package contains unexpected entries.");
    result = run({ tar.getFullPathName(), "-xJf", archive.getFullPathName(), "--no-same-owner", "--no-same-permissions",
                   "-C", staging.getFullPathName(), "--", entry, license }, output, 30000);
    if (result.failed())
        return fail("No se pudo extraer ffmpeg (tar/xz).", "Could not extract ffmpeg (tar/xz).");
    binary = staging.getChildFile(entry);
   #else
    const auto archive = staging.getChildFile("ffmpeg.zip");
    result = download("https://evermeet.cx/ffmpeg/getrelease/zip", archive);
    if (result.failed())
        return result;
    juce::ZipFile zip(archive);
    const int index = zip.getIndexOfFileName("ffmpeg");
    const auto* entry = zip.getEntry(index);
    if (entry == nullptr || entry->isSymbolicLink || entry->uncompressedSize > 300 * 1024 * 1024)
        return fail("El ZIP no contiene un ffmpeg válido.", "ZIP does not contain a valid ffmpeg.");
    result = zip.uncompressEntry(index, staging);
    if (result.failed())
        return fail("No se pudo extraer ffmpeg.", "Could not extract ffmpeg.");
    binary = staging.getChildFile("ffmpeg");
   #endif
    if (::chmod(binary.getFullPathName().toRawUTF8(), S_IRUSR | S_IWUSR | S_IXUSR) != 0)
        return fail("No se pudo dar permiso de ejecución a ffmpeg.", "Could not set ffmpeg execute permission.");
    result = validate(binary);
    if (result.failed())
        return result;
   #if JUCE_LINUX
    if (!staging.getChildFile(license).copyFileTo(target.getSiblingFile("ffmpeg-LICENSE.txt"))
        || !target.getSiblingFile("ffmpeg-SOURCE.txt").replaceWithText(url + "\nSHA-256: 254dbd9798cfd2248168239121a3385f06c6d41919051ebe11a5317c2ac2af5e\n"))
        return fail("No se pudieron conservar los avisos de licencia.", "Could not preserve the license notices.");
   #endif
    // Both paths share a filesystem; rename must not fall back to a destructive copy.
    if (::rename(binary.getFullPathName().toRawUTF8(), target.getFullPathName().toRawUTF8()) != 0)
        return fail("No se pudo publicar ffmpeg; la instalación anterior se conserva.",
                    "Could not install ffmpeg; the previous installation is preserved.");
    return checkInstallation(existing, spanishErrors);
   #else
    return fail("Instala ffmpeg en el sistema y agrégalo al PATH.", "Install ffmpeg on the system and add it to PATH.");
   #endif
}
}
