<?php
/**
 * Regenerate the MANIFEST files that the installer and upgrader use to verify file integrity.
 *
 * Usage: php lib/tools/release/make-manifest.php [--check]
 *
 *   --check  Don't write anything; list the out of date MANIFEST files and exit with status 1
 *            if there are any.
 *
 * There is one MANIFEST in each modules/ and themes/ subdirectory, and a top level one for
 * everything else. File names and contents come from the git index, so "git add" your changes
 * before running this.
 *
 * Files that were listed before but are no longer in git become "R" (removed) lines, which tell
 * upgraders to clean them up. An "R" line is kept until the file is added to git again.
 */

if (PHP_SAPI !== 'cli') {
	exit(1);
}

const FORMAT_LINE = '# File crc32 crc32(crlf) size size(crlf)  or  R File';

/* Files that are in git but aren't part of an install, so they aren't listed. */
const EXCLUDE_PATTERNS = array(
	'#(^|/)MANIFEST$#',
	'#(^|/)test/#',
	/* Local template overrides are meant to be customized */
	'#/templates/(.+/)?local/#',
	'#^lib/tools/(phpunit|release|repository)/#',
	'#^\.git#',
	'#^docker(/|-compose\.yaml$)#',
	'#^(DEVELOPMENT\.md|auto-test\.sh|warnings\.txt)$#',
);

function fail($message) {
	fwrite(STDERR, "make-manifest: $message\n");
	exit(2);
}

/**
 * List the files in the git index.
 * @return array path => blob id
 */
function getTrackedFiles($base) {
	$process = proc_open(
		array('git', '-C', $base, 'ls-files', '--stage', '-z'),
		array(1 => array('pipe', 'w')),
		$pipes
	);
	if (!$process) {
		fail('unable to run git');
	}
	$output = stream_get_contents($pipes[1]);
	fclose($pipes[1]);
	if (proc_close($process) !== 0) {
		fail('git ls-files failed');
	}

	$files = array();
	foreach (explode("\0", rtrim($output, "\0")) as $entry) {
		if (!preg_match('/^(\d+) ([0-9a-f]+) (\d)\t(.+)$/s', $entry, $matches)) {
			fail("unexpected git ls-files output: $entry");
		}
		if ($matches[3] !== '0') {
			fail("unresolved merge conflict in $matches[4]");
		}
		/* Only regular files, not symlinks or submodules */
		if (strncmp($matches[1], '100', 3) === 0) {
			$files[$matches[4]] = $matches[2];
		}
	}
	ksort($files, SORT_STRING);
	return $files;
}

/** Read a blob through a running "git cat-file --batch". */
function readBlob($pipes, $id) {
	fwrite($pipes[0], "$id\n");
	fflush($pipes[0]);
	if (!preg_match('/^[0-9a-f]+ blob (\d+)$/', rtrim((string)fgets($pipes[1])), $matches)) {
		fail("unable to read git blob $id");
	}
	/* The contents are followed by a newline */
	$length = (int)$matches[1] + 1;
	$data = stream_get_contents($pipes[1], $length);
	if (strlen($data) !== $length) {
		fail("unable to read git blob $id");
	}
	return substr($data, 0, -1);
}

function makeFileLine($path, $data) {
	/*
	 * Like git, treat files with an early NUL as binary, and never convert the line endings of
	 * files that already contain a CRLF.
	 */
	$isConvertible = strpos(substr($data, 0, 8000), "\0") === false
		&& strpos($data, "\r\n") === false;
	$crlf = $isConvertible ? str_replace("\n", "\r\n", $data) : $data;
	return sprintf(
		"%s\t%u\t%u\t%d\t%d", $path, crc32($data), crc32($crlf), strlen($data), strlen($crlf)
	);
}

/** Get the path of the MANIFEST that is responsible for the given file. */
function getManifestPath($path) {
	return preg_match('#^(modules|themes)/[^/]+/#', $path, $matches)
		? $matches[0] . 'MANIFEST' : 'MANIFEST';
}

/**
 * Parse an existing MANIFEST.
 * @return array (string revision line, array listed paths, array removed paths)
 */
function parseManifest($contents) {
	$revision = '# $' . 'Revision$';
	$listed = $removed = array();
	foreach (explode("\n", $contents) as $line) {
		if (preg_match('/^# \$Revision\b/', $line)) {
			$revision = $line;
		} else if ($line !== '' && $line[0] !== '#') {
			$fields = explode("\t", $line);
			if ($fields[0] === 'R' && count($fields) === 2) {
				$removed[] = $fields[1];
			} else if (count($fields) === 5) {
				$listed[] = $fields[0];
			} else {
				fail("unexpected MANIFEST line: $line");
			}
		}
	}
	return array($revision, $listed, $removed);
}

$args = array_slice($argv, 1);
$checkOnly = $args === array('--check');
if ($args && !$checkOnly) {
	fail('usage: php make-manifest.php [--check]');
}

$base = dirname(__DIR__, 3);
$tracked = getTrackedFiles($base);

$catFile = proc_open(
	array('git', '-C', $base, 'cat-file', '--batch'),
	array(0 => array('pipe', 'r'), 1 => array('pipe', 'w')),
	$pipes
);
if (!$catFile) {
	fail('unable to run git');
}

$manifests = array();
foreach ($tracked as $path => $id) {
	$manifestPath = getManifestPath($path);
	if (!isset($manifests[$manifestPath])) {
		$manifests[$manifestPath] = array();
	}
	foreach (EXCLUDE_PATTERNS as $pattern) {
		if (preg_match($pattern, $path)) {
			continue 2;
		}
	}
	$manifests[$manifestPath][] = makeFileLine($path, readBlob($pipes, $id));
}
fclose($pipes[0]);
fclose($pipes[1]);
proc_close($catFile);

$outOfDate = 0;
foreach ($manifests as $manifestPath => $fileLines) {
	$fullPath = "$base/$manifestPath";
	$old = '';
	if (file_exists($fullPath)) {
		$old = file_get_contents($fullPath);
		if ($old === false) {
			fail("unable to read $manifestPath");
		}
		$old = str_replace("\r\n", "\n", $old);
	}
	list ($revision, $listed, $removed) = parseManifest($old);

	/* Ignore paths that belong to another MANIFEST, for example after renaming a module. */
	$listed = array_filter($listed, function ($path) use ($manifestPath) {
		return getManifestPath($path) === $manifestPath;
	});
	/* The plugin updater deletes files with an "R" line, so never list a file that exists. */
	$removed = array_filter(
		array_unique(array_merge($removed, $listed)),
		function ($path) use ($tracked) {
			return !isset($tracked[$path]);
		}
	);

	$lines = array_merge(array($revision, FORMAT_LINE), $fileLines);
	foreach ($removed as $path) {
		$lines[] = "R\t$path";
	}
	$new = implode("\n", $lines) . "\n";

	if ($new !== $old) {
		$outOfDate++;
		print(($checkOnly ? 'Out of date: ' : 'Updated: ') . "$manifestPath\n");
		if (!$checkOnly && file_put_contents($fullPath, $new) !== strlen($new)) {
			fail("unable to write $manifestPath");
		}
	}
}

if (!$outOfDate) {
	print("All MANIFEST files are up to date\n");
}
exit($checkOnly && $outOfDate ? 1 : 0);
