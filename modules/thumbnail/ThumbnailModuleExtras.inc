<?php
/*
 * Gallery - a web based photo album viewer and editor
 * Copyright (C) 2000-2008 Bharat Mediratta
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street - Fifth Floor, Boston, MA  02110-1301, USA.
 */

/**
 * Upgrade / activation code
 * @package Thumbnail
 * @author Alan Harder <alan.harder@sun.com>
 * @author Andy Staudacher <ast@gmx.ch>
 * @version $Revision: 18172 $
 * @static
 */
class ThumbnailModuleExtras {

    /**
     * @see GalleryModule::upgrade
     */
    static function upgrade($module, $currentVersion) {
	global $gallery;

	$platform =& $gallery->getPlatform();
	$slash = $platform->getDirectorySeparator();
	$thumbnailDir = $gallery->getConfig('data.gallery.plugins_data') . 'modules' .
	    $slash . 'thumbnail' . $slash;

	if (!isset($currentVersion)) {
	    $currentVersion = '0';
	}

	switch ($currentVersion) {
	case '0':
	    /* Initial install */
	    list ($success) = GalleryUtilities::guaranteeDirExists($thumbnailDir);
	    if (!$success) {
		return GalleryCoreApi::error(ERROR_PLATFORM_FAILURE, __FILE__, __LINE__,
					    "Unable to create directory: $thumbnailDir");
	    }

	    $ret = ThumbnailModuleExtras::_createThumbnailContainer($module);
	    if ($ret) {
		return $ret;
	    }
	    break;

	case '0.8.1':
	case '0.8.2':
	    /* Assign parent to existing ThumbnailImage entities */
	    list ($ret, $rootId) =
		GalleryCoreApi::getPluginParameter('module', 'core', 'id.rootAlbum');
	    if ($ret) {
		return $ret;
	    }

	    $storage =& $gallery->getStorage();
	    $ret = $storage->configureStore($module->getId(), array('ThumbnailImage:1.0'));
	    if ($ret) {
		return $ret;
	    }

	    $query = '
	    INSERT INTO [GalleryChildEntity] SELECT [ThumbnailImage::id], ' . (int)$rootId . '
	    FROM [ThumbnailImage]
	    ';
	    $ret = $storage->execute($query);
	    if ($ret) {
		return $ret;
	    }

	case '0.8.3':
	case '0.8.4':
	case '0.8.5':
	case '0.8.6':
	case '0.8.7':
	case '0.8.8':
	case '0.9.1':
	    /* Move thumbnail dir from g2data/ to g2data/plugins_data */
	    $oldDir = $gallery->getConfig('data.gallery.base') . 'thumbnail' . $slash;
	    if ($platform->is_dir($oldDir)) {
		if (!$platform->rename($oldDir, $thumbnailDir)) {
		    return GalleryCoreApi::error(ERROR_PLATFORM_FAILURE, __FILE__, __LINE__,
						"Unable to move $oldDir to $thumbnailDir");
		}
	    } else {
		list ($success) = GalleryUtilities::guaranteeDirExists($thumbnailDir);
		if (!$success) {
		    return GalleryCoreApi::error(ERROR_PLATFORM_FAILURE, __FILE__, __LINE__,
						"Unable to create $thumbnailDir");
		}
	    }

	case '0.9.2':
	case '0.9.3':
	    /* Now allow thumbnail for root album; remove parent for mime type thumbnails */
	    /* NOTE:
	     * Upgrade code merged into case '1.0.7' since it changes a superset of this case.
	     */

	case '0.9.4':
	case '0.9.5':
	case '0.9.6':
	case '0.9.7':
	case '0.9.8':
	case '1.0.0':
	case '1.0.1':
	case '1.0.2':
	case '1.0.3':
	case '1.0.4':
	case '1.0.5':
	case '1.0.6':
	case '1.0.7':
	    /* Use a new childEntity as the container for all custom thumbnails. */
	    $gallery->guaranteeTimeLimit(60);
	    $storage =& $gallery->getStorage();
	    GalleryCoreApi::requireOnce('modules/thumbnail/classes/ThumbnailImage.class');

	    $ret = ThumbnailModuleExtras::_createThumbnailContainer($module);
	    if ($ret) {
		return $ret;
	    }
	    list ($ret, $containerId) = $module->getParameter('id.container');
	    if ($ret) {
		return $ret;
	    }
	    $containerId = (int)$containerId;

	    list ($ret, $rootId) =
		GalleryCoreApi::getPluginParameter('module', 'core', 'id.rootAlbum');
	    if ($ret) {
		return $ret;
	    }

	    /* Before 0.9.3, mime-type thumbnails had a parentId of rootId. After 0.9.3 it was 0. */
	    $query = '
	    SELECT
	      [ThumbnailImage::id], [ThumbnailImage::fileName]
	    FROM
	      [ThumbnailImage], [GalleryChildEntity]
	    WHERE
	      [ThumbnailImage::id] = [GalleryChildEntity::id]
	      AND
	      [GalleryChildEntity::parentId] IN (?,?)
	    ';
	    list ($ret, $results) =
	    	$gallery->search($query, array((int)$rootId, 0));
	    if ($ret) {
		return $ret;
	    }
	    $ids = $fileNames = array();
	    while ($result = $results->nextResult()) {
		$ids[] = (int)$result[0];
		$fileNames[(int)$result[0]] = $result[1];
	    }

	    $fileSystemEntityQuery = '
		INSERT INTO [GalleryFileSystemEntity] ([::id], [::pathComponent])
		VALUES (?, ?)
	    ';

	    if (!empty($ids)) {
		list ($ret, $lockId) = GalleryCoreApi::acquireWriteLock($ids);
		if ($ret) {
		    return $ret;
		}

		/*
		 * Since the class hierarchy for ThumbnailImage changed in this upgrade,
		 * we can't use loadEntitiesById().
		 */
		$parentIdQuery = '
		UPDATE [GalleryChildEntity]
		SET [::parentId] = ?
		WHERE [GalleryChildEntity::id] = ?
		';

		foreach ($ids as $id) {
		    $gallery->guaranteeTimeLimit(30);
		    /* Change the parent. */
		    $ret = $storage->execute($parentIdQuery, array($containerId, $id));
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }

		    /* Add the necessary rows for a FileSystemEntity. */
		    $ret = $storage->execute($fileSystemEntityQuery, array($id, $fileNames[$id]));
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }
		}

		$ret = GalleryCoreApi::releaseLocks($lockId);
		if ($ret) {
		    return $ret;
		}

		$ret = $storage->checkPoint();
		if ($ret) {
		    return $ret;
		}
	    }

	    /* Custom thumbnails are now stored hierarchically, not flat anymore. */
	    $query = '
	    SELECT
	      [ThumbnailImage::id], [ThumbnailImage::fileName]
	    FROM
	      [ThumbnailImage], [GalleryChildEntity]
	    WHERE
	      [ThumbnailImage::id] = [GalleryChildEntity::id]
	      AND
	      [GalleryChildEntity::parentId] <> ?
	    ';
	    $gallery->guaranteeTimeLimit(30);
	    list ($ret, $results) = $gallery->search($query, array($containerId));
	    if ($ret) {
		return $ret;
	    }
	    $ids = $fileNames = array();
	    while ($result = $results->nextResult()) {
		$ids[] = (int)$result[0];
		$fileNames[(int)$result[0]] = $result[1];
	    }

	    if (!empty($ids)) {
		list ($ret, $lockId) = GalleryCoreApi::acquireWriteLock($ids);
		if ($ret) {
		    return $ret;
		}

		foreach ($ids as $id) {
		    $gallery->guaranteeTimeLimit(30);
		    /* Add the necessary rows for a FileSystemEntity. */
		    $ret = $storage->execute($fileSystemEntityQuery, array($id, $fileNames[$id]));
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }

		    /* Move the custom thumbnail to its new home. */
		    list ($ret, $thumb) = GalleryCoreApi::loadEntitiesById($id, 'ThumbnailImage');
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }
		    /* The entity might be obsolete from the cache. */
		    list ($ret, $thumb) = $thumb->refresh();
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }
		    list ($ret, $path) = $thumb->fetchPath();
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }
		    $dir = dirname($path);
		    list ($success) = GalleryUtilities::guaranteeDirExists($dir);
		    if (!$success) {
			GalleryCoreApi::releaseLocks($lockId);
			return GalleryCoreApi::error(ERROR_BAD_PATH, __FILE__, __LINE__,
						     sprintf("Could not create folder '%s'", $dir));
		    }
		    $oldPath = $thumb->getThumbnailDir() . $fileNames[$id];
		    if ($platform->file_exists($oldPath)) {
			$success = $platform->rename($oldPath, $path);
		    	if (!$success) {
			    GalleryCoreApi::releaseLocks($lockId);
			    return GalleryCoreApi::error(ERROR_BAD_PATH, __FILE__, __LINE__,
					sprintf("Failed to rename(%s, %s)", $oldPath, $path));
			}
		    } else {
			$message = sprintf('Moving custom thumbnail with id %d and parentId %d ' .
					   'failed! File "%s" does not exist.', $thumb->getId(),
					   $thumb->getparentId(), $oldPath);
			if (!$platform->file_exists($path)) {
			    /* Ignore failure */
			    $platform->copy(
				dirname(dirname(__FILE__)) . '/core/data/broken-image.gif', $path);
			    $gallery->debug($message . ' Using image placeholder instead.');
			} else {
			    $gallery->debug($message . " And file $path already exists, skipping.");
			}
		    }
		    $ret = $thumb->save();
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }

		    /* Atomic transactions for each operation that involves moving of a file */
		    $ret = $storage->checkPoint();
		    if ($ret) {
			GalleryCoreApi::releaseLocks($lockId);
			return $ret;
		    }
		}

		$ret = GalleryCoreApi::releaseLocks($lockId);
		if ($ret) {
		    return $ret;
		}
	    }

	    /*
	     * We no longer need the fileName in the ThumbnailImage class since it inherits
	     * the pathComponent from FileSystemEntity.
	     */
	    $ret = $storage->configureStore($module->getId(), array('ThumbnailImage:1.1'));
	    if ($ret) {
		return $ret;
	    }

	case '1.0.8':
	case '1.0.9':
	case '1.0.9.1':
	    /* .mo file migration */
	case '1.0.10':
	case '1.0.11':
	    /* Refactored to new event registration from core API 7.34 */
	case '1.0.12':
	    /* Require minimum core API 7.45 */
	case '1.0.13':
	case '1.0.14':
	    /*
	     * Listen for other modules being activated/deactivated, and drop built-in default
	     * images for types a toolkit now handles.  The listener is registered and the
	     * defaults are synced when the module is reactivated after this upgrade.
	     */

	case 'end of upgrade path':
	    /*
	     * Leave this bogus case at the end of the legitimate case statements so that we
	     * always properly terminate our upgrade path with a break.
	     */
	    break;

	default:
	    return GalleryCoreApi::error(ERROR_BAD_PLUGIN, __FILE__, __LINE__,
					 sprintf('Unknown module version %s', $currentVersion));
	}

	return null;
    }

    /**
     * @see GalleryModule::activate
     */
    static function activate($postActivationEvent=true) {
	GalleryCoreApi::requireOnce('modules/thumbnail/classes/ThumbnailHelper.class');

	/* Register toolkit operation for any mime type settings already in the database */
	list ($ret, $mimeTypeMap) = ThumbnailHelper::fetchMimeTypeMap();
	if ($ret) {
	    return array($ret, null);
	}
	if (!empty($mimeTypeMap)) {
	    $ret = ThumbnailHelper::registerToolkitOperation(array_keys($mimeTypeMap));
	    if ($ret) {
		return array($ret, null);
	    }
	}

	/* Use the built-in default images for types that nothing else can thumbnail */
	$ret = ThumbnailModuleExtras::syncDefaults();
	if ($ret) {
	    return array($ret, null);
	}

	return array(null, null);
    }

    /**
     * The built-in default images, and the mime types each one may be used for.
     *
     * @return array string image file name => array of mime types
     */
    static function getDefaultImages() {
	return array(
	    'G2audio.jpg' => array('audio/mpeg', 'audio/x-wav', 'audio/x-aiff',
				   'audio/midi', 'audio/basic', 'audio/x-ms-wma'),
	    'G2video.jpg' => array('video/mpeg', 'video/quicktime', 'video/x-msvideo',
				   'video/x-ms-asf', 'video/x-ms-wmv', 'video/x-flv'));
    }

    /**
     * Keep the built-in default images in step with the toolkits that are active.
     *
     * A default image is only a fallback for types that no real toolkit can thumbnail.  If it
     * stays mapped once a toolkit (such as ffmpeg for video) handles the type, new items get an
     * operation sequence that can never be built ("thumbnail|150;convert-to-image/jpeg": the
     * default image is already a JPEG, and no toolkit converts a JPEG to a JPEG), so their
     * thumbnails are always broken.  So:
     *  - remove a default mapping when another toolkit now handles its type, and rewrite the
     *    thumbnails of existing items of that type to use that toolkit instead;
     *  - restore a default mapping for a type that no image is mapped to and no toolkit handles,
     *    e.g. when ffmpeg has been deactivated.
     * Only the built-in images are touched; images an administrator chose are left alone.
     *
     * Called on activation of this module, and when any other module is activated or
     * deactivated (since that can change which toolkits are available).
     *
     * @return GalleryStatus a status code
     */
    static function syncDefaults() {
	GalleryCoreApi::requireOnce('modules/thumbnail/classes/ThumbnailHelper.class');
	GalleryCoreApi::requireOnce('modules/thumbnail/classes/ThumbnailImage.class');

	list ($ret, $builtInIds) = ThumbnailModuleExtras::_fetchBuiltInImageIds();
	if ($ret) {
	    return $ret;
	}

	/* Remove default mappings that another toolkit now handles */
	$prunedMimeTypes = array();
	foreach (ThumbnailModuleExtras::getDefaultImages() as $imageName => $defaultMimeTypes) {
	    if (!isset($builtInIds[$imageName])) {
		continue;
	    }
	    list ($ret, $image) =
		GalleryCoreApi::loadEntitiesById($builtInIds[$imageName], 'ThumbnailImage');
	    if ($ret) {
		return $ret;
	    }
	    foreach ($image->getItemMimeTypesList() as $mimeType) {
		if (!in_array($mimeType, $defaultMimeTypes)) {
		    continue;
		}
		list ($ret, $isSupported) =
		    ThumbnailModuleExtras::_isSupportedByOtherToolkit($mimeType);
		if ($ret) {
		    return $ret;
		}
		if ($isSupported) {
		    $ret = ThumbnailHelper::updateItem($image->getId(), $mimeType, false);
		    if ($ret) {
			return $ret;
		    }
		    $prunedMimeTypes[] = $mimeType;
		}
	    }
	}

	if (!empty($prunedMimeTypes)) {
	    $ret = ThumbnailModuleExtras::_rebaseItemThumbnails($prunedMimeTypes);
	    if ($ret) {
		return $ret;
	    }
	}

	/* Restore defaults for types that nothing handles */
	list ($ret, $mimeTypeMap) = ThumbnailHelper::fetchMimeTypeMap();
	if ($ret) {
	    return $ret;
	}
	foreach (ThumbnailModuleExtras::getDefaultImages() as $imageName => $defaultMimeTypes) {
	    foreach ($defaultMimeTypes as $mimeType) {
		if (isset($mimeTypeMap[$mimeType])) {
		    /* Some image (built-in or the administrator's) already covers it */
		    continue;
		}
		list ($ret, $isSupported) =
		    ThumbnailModuleExtras::_isSupportedByOtherToolkit($mimeType);
		if ($ret) {
		    return $ret;
		}
		if ($isSupported) {
		    continue;
		}

		if (isset($builtInIds[$imageName])) {
		    $ret = ThumbnailHelper::updateItem($builtInIds[$imageName], $mimeType);
		    if ($ret) {
			return $ret;
		    }
		} else {
		    list ($ret, $builtInIds[$imageName]) = ThumbnailHelper::addItem(
			$mimeType, null, $imageName,
			dirname(__FILE__) . '/images/' . $imageName, 'image/jpeg',
			array('width' => 400, 'height' => 352), new ThumbnailImage());
		    if ($ret) {
			return $ret;
		    }
		}
		$mimeTypeMap[$mimeType] = $builtInIds[$imageName];
	    }
	}

	return null;
    }

    /**
     * Find the built-in default images that exist, including ones with no mime types left.
     * They live in the module's thumbnail container under their original file names; custom
     * thumbnails for individual items have the item as their parent instead.
     *
     * @return array GalleryStatus a status code
     *               array string image file name => int ThumbnailImage id
     * @access private
     */
    static function _fetchBuiltInImageIds() {
	list ($ret, $containerId) =
	    GalleryCoreApi::getPluginParameter('module', 'thumbnail', 'id.container');
	if ($ret) {
	    return array($ret, null);
	}

	list ($ret, $thumbnails) = ThumbnailHelper::fetchThumbnails(true);
	if ($ret) {
	    return array($ret, null);
	}

	$defaultImages = ThumbnailModuleExtras::getDefaultImages();
	$ids = array();
	foreach ($thumbnails as $id => $pathComponent) {
	    if (!isset($defaultImages[$pathComponent]) || isset($ids[$pathComponent])) {
		continue;
	    }
	    list ($ret, $image) = GalleryCoreApi::loadEntitiesById($id, 'ThumbnailImage');
	    if ($ret) {
		return array($ret, null);
	    }
	    if ($image->getParentId() == $containerId) {
		$ids[$pathComponent] = $id;
	    }
	}

	return array(null, $ids);
    }

    /**
     * Can a toolkit other than this module's make a thumbnail for the given mime type, either
     * directly or by converting to a JPEG first and thumbnailing that?
     *
     * @param string $mimeType
     * @return array GalleryStatus a status code
     *               boolean
     * @access private
     */
    static function _isSupportedByOtherToolkit($mimeType) {
	list ($ret, $thumbnailers) = GalleryCoreApi::getToolkitOperationMimeTypes('thumbnail');
	if ($ret) {
	    return array($ret, null);
	}
	list ($ret, $jpegConverters) =
	    GalleryCoreApi::getToolkitOperationMimeTypes('convert-to-image/jpeg');
	if ($ret) {
	    return array($ret, null);
	}

	$others = array('Thumbnail');
	if (isset($thumbnailers[$mimeType])
		&& array_diff($thumbnailers[$mimeType], $others)) {
	    return array(null, true);
	}
	if (isset($jpegConverters[$mimeType])
		&& array_diff($jpegConverters[$mimeType], $others)
		&& isset($thumbnailers['image/jpeg'])
		&& array_diff($thumbnailers['image/jpeg'], $others)) {
	    return array(null, true);
	}

	return array(null, false);
    }

    /**
     * Rewrite the thumbnails of items of the given mime types, which were set up to use a
     * default image, so that they are made by whichever toolkit now handles those types.  The
     * cached files are expired, so each thumbnail is rebuilt the next time it is needed.
     *
     * Covers both thumbnails that show the default image ("thumbnail|150") and ones that are
     * broken because the default image was mapped while another toolkit also handled the type
     * ("thumbnail|150;convert-to-image/jpeg").  Custom thumbnails picked for an item have an
     * image as their source, not the item, so they are not affected.
     *
     * @param array $mimeTypes
     * @return GalleryStatus a status code
     * @access private
     */
    static function _rebaseItemThumbnails($mimeTypes) {
	global $gallery;

	$query = sprintf('
	SELECT [GalleryDerivative::id], [GalleryDataItem::id], [GalleryDataItem::mimeType]
	FROM [GalleryDerivative], [GalleryDataItem]
	WHERE [GalleryDerivative::derivativeSourceId] = [GalleryDataItem::id]
	  AND [GalleryDerivative::derivativeType] = ?
	  AND [GalleryDerivative::derivativeOperations] LIKE ?
	  AND [GalleryDataItem::mimeType] IN (%s)
	', GalleryUtilities::makeMarkers(count($mimeTypes)));
	$data = array_merge(array(DERIVATIVE_TYPE_IMAGE_THUMBNAIL, 'thumbnail|%'), $mimeTypes);

	$gallery->guaranteeTimeLimit(60);
	list ($ret, $searchResults) = $gallery->search($query, $data);
	if ($ret) {
	    return $ret;
	}
	/* Read them all before changing anything */
	$results = array();
	while ($result = $searchResults->nextResult()) {
	    $results[] = $result;
	}

	foreach ($results as $result) {
	    list ($derivativeId, $sourceId, $sourceMimeType) = $result;
	    $gallery->guaranteeTimeLimit(30);

	    list ($ret, $derivative) =
		GalleryCoreApi::loadEntitiesById((int)$derivativeId, 'GalleryDerivative');
	    if ($ret) {
		return $ret;
	    }

	    /* Drop the conversion that followed the default image, then rebuild the sequence */
	    $operations = implode(';', array_filter(
		explode(';', $derivative->getDerivativeOperations()),
		function ($operation) { return $operation != 'convert-to-image/jpeg'; }));
	    list ($ret, $operations, $outputMimeType) =
		GalleryCoreApi::makeSupportedViewableOperationSequence(
		    $sourceMimeType, $operations);
	    if ($ret) {
		return $ret;
	    }
	    if (empty($operations) || $operations == $derivative->getDerivativeOperations()) {
		/* Nothing can make this thumbnail differently; leave it alone */
		continue;
	    }

	    list ($ret, $source) = GalleryCoreApi::loadEntitiesById((int)$sourceId,
								      'GalleryDataItem');
	    if ($ret) {
		return $ret;
	    }

	    list ($ret, $lockId) = GalleryCoreApi::acquireWriteLock($derivative->getId());
	    if ($ret) {
		return $ret;
	    }
	    list ($ret, $derivative) = $derivative->refresh();
	    if ($ret) {
		GalleryCoreApi::releaseLocks($lockId);
		return $ret;
	    }

	    $derivative->setDerivativeOperations($operations);
	    $derivative->setMimeType($outputMimeType);
	    $ret = GalleryCoreApi::estimateDerivativeDimensions($derivative, $source);
	    if ($ret) {
		GalleryCoreApi::releaseLocks($lockId);
		return $ret;
	    }
	    $ret = $derivative->expireCache();
	    if ($ret) {
		GalleryCoreApi::releaseLocks($lockId);
		return $ret;
	    }
	    $ret = $derivative->save();
	    if ($ret) {
		GalleryCoreApi::releaseLocks($lockId);
		return $ret;
	    }

	    $ret = GalleryCoreApi::releaseLocks($lockId);
	    if ($ret) {
		return $ret;
	    }
	}

	return null;
    }

    /**
     * Create the container entity for all the custom thumbnails.
     * @param ThumbnailModule $module
     * @return GalleryStatus a status code
     */
    static function _createThumbnailContainer($module) {
	list ($ret, $container) =
		GalleryCoreApi::newFactoryInstance('GalleryEntity', 'GalleryChildEntity');
	if ($ret) {
	    return $ret;
	}
	$ret = $container->createRoot();
	if ($ret) {
	    return $ret;
	}
	$ret = $container->save();
	if ($ret) {
	    return $ret;
	}

	$ret = $module->setParameter('id.container', $container->getId());
	if ($ret) {
	    return $ret;
	}

	return null;
    }
}
?>
