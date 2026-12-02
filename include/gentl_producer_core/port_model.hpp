#pragma once

/// @file
/// @brief GenTL register access and XML port metadata.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <GenTL.h>

namespace gentl_producer_core {

/// Input for an XML file URL relative to the loaded CTI.
struct XmlFileInfo {
  /// XML path relative to the CTI directory.
  std::string relative_path;
  /// GenApi schema major version.
  std::int32_t schema_major = 1;
  /// GenApi schema minor version.
  std::int32_t schema_minor = 1;
  /// XML file major version.
  std::int32_t file_major = 0;
  /// XML file minor version.
  std::int32_t file_minor = 1;
  /// XML file subminor version.
  std::int32_t file_subminor = 0;
};

/// GenTL URL metadata for one XML document.
struct PortUrlInfo {
  /// Complete GenTL URL.
  std::string url;
  /// XML filename.
  std::string filename;
  /// GenApi schema major version.
  std::int32_t schema_major = 1;
  /// GenApi schema minor version.
  std::int32_t schema_minor = 1;
  /// XML file major version.
  std::int32_t file_major = 0;
  /// XML file minor version.
  std::int32_t file_minor = 1;
  /// XML file subminor version.
  std::int32_t file_subminor = 0;
  /// Start address for a local XML register.
  std::uint64_t file_register_address = 0;
  /// XML file size in bytes.
  std::uint64_t file_size = 0;
  /// GenTL URL scheme.
  GenTL::URL_SCHEME_ID scheme = GenTL::URL_SCHEME_FILE;
};

/// Identity and access metadata reported for a GenTL port.
struct PortDescriptor {
  /// Port ID.
  std::string id;
  /// Port vendor.
  std::string vendor;
  /// Port model.
  std::string model;
  /// GenTL transport-layer type string.
  std::string tl_type;
  /// GenTL module name.
  std::string module_name;
  /// Port name.
  std::string port_name;
  /// Port version string.
  std::string version;
  /// Advertised byte order is little-endian.
  bool little_endian = true;
  /// Advertised port read access.
  bool read_access = true;
  /// Advertised port write access.
  bool write_access = false;
};

/**
 * GenTL port metadata, XML URLs and register storage or callbacks.
 *
 * The caller serializes data-backed accesses and custom register callbacks,
 * and keeps callback captures alive. Register flags govern individual
 * transfers. Descriptor flags advertise overall port capabilities.
 */
class PortModel {
public:
  /**
   * Callback for a transfer within one register. Its arguments are the byte
   * offset in the region, the transfer span and a write flag. For writes,
   * treat the span as read-only. Return GC_ERR_SUCCESS after transferring the
   * entire span or a GenTL error without transferring any bytes.
   */
  using AccessCallback = std::function<GenTL::GC_ERROR(
      std::uint64_t offset, std::span<std::byte> bytes, bool write)>;

  /// Contiguous byte-addressed region backed by data or a callback.
  struct RegisterRegion {
    /// First byte address.
    std::uint64_t address = 0;
    /// Storage used when access is empty.
    std::vector<std::byte> data;
    /// Region length in bytes. Zero selects data.size(). With data backing, the
    /// length must fit in data.
    std::uint64_t size = 0;
    /// Whether the region allows reads.
    bool readable = true;
    /// Whether the region allows writes.
    bool writable = false;
    /// Optional callback that supplies the region's contents.
    AccessCallback access;
  };

  /**
   * Construct a port from its metadata and register regions.
   * @param descriptor Port identity and advertised permissions.
   * @param urls XML URLs in enumeration order.
   * @param registers Register regions in lookup order. A transfer selects the
   * first region that contains the complete request.
   */
  PortModel(PortDescriptor descriptor, std::vector<PortUrlInfo> urls,
            std::vector<RegisterRegion> registers = {});

  /**
   * Access the port metadata.
   * @return Reference to the descriptor stored in this model.
   */
  [[nodiscard]] const PortDescriptor &descriptor() const noexcept;

  /**
   * Access the XML URL list.
   * @return Reference to the ordered URLs stored in this model.
   */
  [[nodiscard]] const std::vector<PortUrlInfo> &urls() const noexcept;

  /**
   * Read bytes from a single register region.
   * @param address First byte address to read.
   * @param[out] buffer Non-null destination with room for the requested bytes.
   * @param[in,out] size Requested byte count. Receives bytes transferred, zero
   * on failure when the pointer is valid.
   * @return GC_ERR_SUCCESS, GC_ERR_INVALID_PARAMETER for a null argument,
   * GC_ERR_INVALID_ADDRESS if no region contains the request,
   * GC_ERR_ACCESS_DENIED if the region is unreadable, or the callback's error.
   */
  GenTL::GC_ERROR read(std::uint64_t address, void *buffer,
                       std::size_t *size) const;

  /**
   * Write bytes to a single register region.
   * @param address First byte address to write.
   * @param buffer Non-null source containing the requested bytes.
   * @param[in,out] size Requested byte count. Receives bytes transferred, zero
   * on failure when the pointer is valid.
   * @return GC_ERR_SUCCESS, GC_ERR_INVALID_PARAMETER for a null argument,
   * GC_ERR_INVALID_ADDRESS if no region contains the request,
   * GC_ERR_ACCESS_DENIED if the region is unwritable, or the callback's error.
   */
  GenTL::GC_ERROR write(std::uint64_t address, const void *buffer,
                        std::size_t *size);

private:
  [[nodiscard]] const RegisterRegion *find_region(std::uint64_t address,
                                                  std::size_t size) const;
  [[nodiscard]] RegisterRegion *find_region(std::uint64_t address,
                                            std::size_t size);

  PortDescriptor descriptor_;
  std::vector<PortUrlInfo> urls_;
  std::vector<RegisterRegion> registers_;
};

/// Callable returning the current integer register value.
using IntegerGetter = std::function<std::uint64_t()>;
/// Callable accepting an integer register value and returning a GenTL status.
using IntegerSetter = std::function<GenTL::GC_ERROR(std::uint64_t)>;
/// Callable returning the current string register value.
using StringGetter = std::function<std::string()>;

/**
 * Create an eight-byte integer register in host byte order.
 *
 * Calls to the getter and setter, including partial read-modify-write, are
 * serialized. Callbacks must avoid re-entering the register and taking locks
 * already held by the caller. A setter without a getter accepts only complete
 * eight-byte writes.
 * @param address First byte address of the region.
 * @param getter Value provider, or empty to disable reads.
 * @param setter Value writer, or empty to disable writes.
 * @return Register region backed by the supplied callbacks.
 */
PortModel::RegisterRegion integer_register(std::uint64_t address,
                                           IntegerGetter getter,
                                           IntegerSetter setter = {});

/**
 * Create a read-only string register of fixed byte length. For nonzero length,
 * the value is truncated to leave room for a null terminator and zero-padded.
 * @param address First byte address of the region.
 * @param length Register length in bytes.
 * @param getter Text provider, or empty to disable reads.
 * @return Register region backed by the getter.
 */
PortModel::RegisterRegion
string_register(std::uint64_t address, std::size_t length, StringGetter getter);

/// Default register address used for embedded XML documents.
inline constexpr std::uint64_t embedded_xml_address = 0x20000000ULL;

/**
 * Build a port with a local XML URL and a read-only copy of the XML bytes.
 * @param descriptor Metadata to report for the port.
 * @param filename Filename to publish in the local URL.
 * @param xml XML document bytes to embed, excluding any terminator.
 * @param registers Other register regions exposed by the port.
 * @param xml_address Address of the XML region. Keep it clear of other registers.
 * @return Owned port model with the XML region and supplied registers.
 */
std::unique_ptr<PortModel>
make_embedded_xml_port(PortDescriptor descriptor, std::string_view filename,
                       std::string_view xml,
                       std::vector<PortModel::RegisterRegion> registers = {},
                       std::uint64_t xml_address = embedded_xml_address);

/**
 * Build a port descriptor with read access and little-endian byte order.
 * @param id Port ID.
 * @param vendor Port vendor.
 * @param model Port model.
 * @param tl_type GenTL transport-layer type string.
 * @param module_name GenTL module name.
 * @param port_name Port name.
 * @param version Port version string.
 * @param write_access Whether to advertise port write access.
 * @return Descriptor with the supplied identity and access metadata.
 */
PortDescriptor make_descriptor(std::string id, std::string vendor,
                               std::string model, std::string tl_type,
                               std::string module_name, std::string port_name,
                               std::string version, bool write_access = false);

/**
 * Locate the directory containing the loaded runtime module.
 * @return Parent directory of cti_runtime_path() using its default fallback.
 */
[[nodiscard]] std::filesystem::path cti_runtime_directory();

/**
 * Resolve the path of the ELF module containing the runtime. The loader path
 * is captured at module load time so subsequent directory changes are harmless.
 * @param fallback Path used if loader resolution fails. Relative paths resolve
 * against the current working directory. An empty fallback uses producer.cti.
 * @return Absolute module path, or the absolute fallback path.
 * @throws std::filesystem::filesystem_error If fallback resolution requires
 * the current directory and it cannot be obtained.
 */
[[nodiscard]] std::filesystem::path
cti_runtime_path(const std::filesystem::path &fallback = {});

/**
 * Build percent-encoded file URLs for external GenApi XML.
 * @param files XML files and their version metadata.
 * @return URL metadata in input order, with paths resolved from the CTI
 * directory and a zero file size when size lookup fails.
 */
std::vector<PortUrlInfo>
make_file_urls(std::initializer_list<XmlFileInfo> files);

} // namespace gentl_producer_core
