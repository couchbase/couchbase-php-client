#!/usr/bin/env ruby
# frozen_string_literal: true

#    Copyright 2020-Present Couchbase, Inc.
#
#  Licensed under the Apache License, Version 2.0 (the "License");
#  you may not use this file except in compliance with the License.
#  You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
#  Unless required by applicable law or agreed to in writing, software
#  distributed under the License is distributed on an "AS IS" BASIS,
#  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#  See the License for the specific language governing permissions and
#  limitations under the License.

require "English"
require "fileutils"
require "json"
require "rbconfig"
require "shellwords"

DEFAULT_PHP_NAME = "php"
CB_PHP_NAME = ENV.fetch("CB_PHP_NAME", DEFAULT_PHP_NAME)

DEFAULT_PHP_PREFIX =
  case RbConfig::CONFIG["target_os"]
  when /darwin/
    `brew --prefix php 2>/dev/null`.strip
  else
    "/usr"
  end

CB_PHP_PREFIX = ENV.fetch("CB_PHP_PREFIX", DEFAULT_PHP_PREFIX)

def which(name)
  ENV.fetch("PATH", "")
     .split(File::PATH_SEPARATOR)
     .map { |path| [path, name].join(File::SEPARATOR) + RbConfig::CONFIG["EXEEXT"] }
     .find { |file| File.executable?(file) }
end

def windows?
  RbConfig::CONFIG["target_os"].match?(/mingw/)
end

CB_PHP_EXECUTABLE =
  if windows?
    which("php")
  else
    ENV.fetch("CB_PHP_EXECUTABLE", File.join(CB_PHP_PREFIX, "bin", CB_PHP_NAME))
  end

def run(*args)
  puts
  args.flatten.compact!
  pp args
  system(*args) || abort("command returned non-zero status (#{$CHILD_STATUS}): #{args.join(' ')}")
end

def download_file(url, destination, attempts: 5)
  FileUtils.mkdir_p(File.dirname(destination))
  tmp = "#{destination}.tmp.#{Process.pid}"
  delay = 2
  attempts.times do |attempt|
    FileUtils.rm_f(tmp)
    cmd = ["curl", "-fsSL", "--connect-timeout", "15", "--max-time", "120", "-o", tmp, url]
    puts
    pp cmd
    if system(*cmd)
      FileUtils.mv(tmp, destination)
      return
    end
    FileUtils.rm_f(tmp)
    abort("failed to download #{url} after #{attempts} attempts (#{$CHILD_STATUS})") if attempt + 1 >= attempts

    warn "download failed (attempt #{attempt + 1}/#{attempts}); retrying in #{delay}s"
    sleep(delay)
    delay *= 2
  end
end

def capture(*args)
  puts
  args.flatten.compact!
  pp args
  command = args.join(" ")
  output = IO.popen(args, err: [:child, :out], &:read)
  abort("command returned non-zero status (#{$CHILD_STATUS}): #{command}") unless $CHILD_STATUS.success?
  output
end

def find_extension(name_pattern, project_root, module_location_candidates)
  module_names = [
    "#{name_pattern}.#{RbConfig::CONFIG['DLEXT']}",
    "#{name_pattern}.#{RbConfig::CONFIG['SOEXT']}",
    "#{name_pattern}.so",
  ].map { |name| ["php_#{name}", name] }.flatten

  module_locations = module_names.map do |name|
    [
      "#{project_root}/modules/#{name}",
      "#{project_root}/#{name}",
    ] + Dir["#{project_root}/couchbase*/**/#{name}"]
  end.flatten.sort.uniq

  module_locations.each { |path| module_location_candidates << path }
  module_locations.find { |path| File.exist?(path) }
end

if ENV["CB_VALGRIND"]
  ENV["USE_ZEND_ALLOC"] = 0
  ENV["ZEND_DONT_UNLOAD_MODULES"] = 1
end

project_root = File.expand_path(File.join(__dir__, ".."))
build_root = File.join(project_root, "build")

caves_binary = File.join(build_root, windows? ? "gocaves.exe" : "gocaves")
unless File.file?(caves_binary)
  caves_version = "v0.0.1-104"
  basename =
    case RbConfig::CONFIG["target_os"]
    when /darwin/
      case RUBY_PLATFORM
      when /arm64/
        "gocaves-macos-arm64"
      else
        "gocaves-macos"
      end
    when /linux/
      case RbConfig::CONFIG["arch"]
      when /aarch64/
        "gocaves-linux-arm64"
      else
        "gocaves-linux-amd64"
      end
    when /mingw/
      case RbConfig::CONFIG["arch"]
      when /aarch64|arm64/
        "gocaves-windows-arm64.exe"
      else
        "gocaves-windows.exe"
      end
    else
      abort(format('unexpected architecture, please update "%<this_file>s", your target_os="%<os>s", arch="%<arch>s"',
                   this_file: File.realpath(__FILE__),
                   os: RbConfig::CONFIG["target_os"],
                   arch: RbConfig::CONFIG["arch"]))
    end
  caves_url = "https://github.com/couchbaselabs/gocaves/releases/download/#{caves_version}/#{basename}"
  download_file(caves_url, caves_binary)
  run("chmod a+x #{caves_binary.shellescape}") unless windows?
end

php_unit_phar = File.join(build_root, "phpunit.phar")
unless File.file?(php_unit_phar)
  php_unit_version = "10.5.38"
  php_unit_url = "https://phar.phpunit.de/phpunit-#{php_unit_version}.phar"
  download_file(php_unit_url, php_unit_phar)
end

module_location_candidates = []
ext = find_extension("couchbase", project_root, module_location_candidates)
abort "Unable to find the module. Candidates: #{module_location_candidates.inspect}" unless ext

extra_php_args = ["-d", "extension=#{ext}"]

def find_test_method_at_line(file_path, line_number)
  return nil unless File.file?(file_path)

  methods = []
  File.foreach(file_path).with_index(1) do |line, idx|
    if (match = line.match(/\bfunction\s+(\w+)\s*\(/))
      methods << {name: match[1], line: idx}
    end
  end

  method = methods.reverse_each.find { |m| m[:line] <= line_number }
  method && method[:name].start_with?("test") ? method[:name] : nil
end

def parse_test_arg(arg, project_root)
  return [arg] if arg.start_with?("-")

  match = arg.match(/\A(.+):(\d+)\z/)
  return [arg] unless match

  file_path = File.expand_path(match[1], project_root)
  return [arg] unless File.file?(file_path)

  method_name = find_test_method_at_line(file_path, match[2].to_i)
  if method_name
    ["--filter", "/::#{Regexp.escape(method_name)}($| )/", file_path]
  else
    [file_path]
  end
end

tests = ARGV.flat_map { |arg| parse_test_arg(arg, project_root) }
has_test_path = tests.any? do |arg|
  !arg.start_with?("-") && File.exist?(File.expand_path(arg, project_root))
end
tests << File.join(project_root, "tests") if tests.empty? || (tests.any? { |arg| arg.start_with?("-") } && !has_test_path)
results_xml = File.join(project_root, "results.xml")

logs_dir = File.join(project_root, "logs")
FileUtils.mkdir_p(logs_dir)

log_args =
  if ENV["CI"]
    [
      "-d", "couchbase.log_stderr=0",
      "-d", "couchbase.log_path=#{File.join(logs_dir, 'tests.log').shellescape}"
    ]
  else
    ["-d", "couchbase.log_stderr=1"]
  end

if (log_level = ENV.fetch("TEST_LOG_LEVEL", nil))
  log_args << "-d" << "couchbase.log_level=#{log_level}"
end

if windows?
  extra_php_args << "-d" << "extension=sockets"
  extra_php_args << "-d" << "extension=mbstring"
end

# tests that start php-cgi workers pass these on to them
ENV["TEST_PHP_ARGS"] = JSON.generate([*extra_php_args, "-d", "couchbase.log_php_log_err=0", *log_args])

Dir.chdir(project_root) do
  run(CB_PHP_EXECUTABLE, *extra_php_args, "-m")
  puts capture(CB_PHP_EXECUTABLE, *extra_php_args, "-i")
    .split("\n")
    .grep(/couchbase/i)
    .join("\n")
  run(CB_PHP_EXECUTABLE,
      *extra_php_args,
      "-d", "couchbase.log_php_log_err=0",
      *log_args,
      php_unit_phar,
      "--color",
      "--display-notices",
      "--display-warnings",
      "--display-errors",
      "--testdox",
      *tests,
      "--log-junit", results_xml)
end
