<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="es" sourcelanguage="en_US">
<context>
    <name>(ArchiveUtils)</name>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="52"/>
        <source>Cannot find the MythArchive work directory.
Have you set the correct path in the settings?</source>
        <translation>No se encuentra el directorio de trabajo de MythArchive.
¿Has seleccionado la ruta correcta en la configuración?</translation>
    </message>
</context>
<context>
    <name>(MythArchiveMain)</name>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="105"/>
        <source>Found a lock file but the owning process isn&apos;t running!
Removing stale lock file.</source>
        <translation>¡Se encontró un fichero de bloqueo pero su proceso propietario no está ejecutándose!
Eliminando el fichero de bloqueo abandonado.</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="216"/>
        <source>Last run did not create a playable DVD.</source>
        <translation>La última ejecución no creó un DVD reproducible.</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="223"/>
        <source>Last run failed to create a DVD.</source>
        <translation>La última ejecución no logró crear un DVD.</translation>
    </message>
</context>
<context>
    <name>ArchiveFileSelector</name>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="206"/>
        <source>Find File To Import</source>
        <translation>Buscar Fichero a Importar</translation>
    </message>
    <message>
        <source>Next</source>
        <translation type="vanished">Siguiente</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Back</source>
        <translation type="vanished">Atrás</translation>
    </message>
    <message>
        <source>Home</source>
        <translation type="vanished">Inicio</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="266"/>
        <source>The selected item is not a valid archive file!</source>
        <translation>¡El ítem seleccionado no es un fichero de archivo válido!</translation>
    </message>
</context>
<context>
    <name>ArchiveSettings</name>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="19"/>
        <source>MythArchive Temp Directory</source>
        <translation>Directorio temporal de MythArchive</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="22"/>
        <source>Location where MythArchive should create its temporary work files. LOTS of free space required here.</source>
        <translation>Lugar donde MythArchive creará sus archivos temporales de trabajo. Se requiere MUCHO espacio libre.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="34"/>
        <source>MythArchive Share Directory</source>
        <translation>Directorio compartido de MythArchive</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="37"/>
        <source>Location where MythArchive stores its scripts, intro movies and theme files</source>
        <translation>Lugar donde MythArchive almacena sus scripts, películas de intro y archivos de temas</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="49"/>
        <source>Video format</source>
        <translation>Formato de video</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="54"/>
        <source>Video format for DVD recordings, PAL or NTSC.</source>
        <translation>Formato de video para grabaciones DVD, PAL o NTSC.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="63"/>
        <source>File Selector Filter</source>
        <translation>Filtro Selector de Archivos</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="66"/>
        <source>The file name filter to use in the file selector.</source>
        <translation>El filtro de nombres de archivo a usar en el selector.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="75"/>
        <source>Location of DVD</source>
        <translation>Dispositivo de DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="78"/>
        <source>Which DVD drive to use when burning discs.</source>
        <translation>Qué unidad DVD usar para grabar discos.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="88"/>
        <source>DVD Drive Write Speed</source>
        <translation>Velocidad de Escritura de la Unidad DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="91"/>
        <source>This is the write speed to use when burning a DVD. Set to 0 to allow growisofs to choose the fastest available speed.</source>
        <translation>Velocidad de escritura al grabar un DVD. Seleccionar 0 permite a growisofs elegir la velocidad más rápida disponible.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="102"/>
        <source>Command to play DVD</source>
        <translation>Comando para reproducir un DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="105"/>
        <source>Command to run when test playing a created DVD. &apos;Internal&apos; will use the internal MythTV player. %f will be replaced with the path to the created DVD structure eg. &apos;xine -pfhq --no-splash dvd:/%f&apos;.</source>
        <translation>Comando a ejecutar cuando se prueba un DVD creado. &apos;Internal&apos; utilizará el reproductor interno de MythTV. %f se sustituirá por la ruta de la estructura del DVD creado ej: &apos;xine -pfhq --no-splash dvd:/%f&apos;.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="118"/>
        <source>Copy remote files</source>
        <translation>Copiar ficheros remotos</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="121"/>
        <source>If set files on remote filesystems will be copied over to the local filesystem before processing. Speeds processing and reduces bandwidth on the network</source>
        <translation>Si se activa, los archivos remotos se copiarán al sistema de archivos local antes de procesarlos. Acelera el procesado y reduce el ancho de banda de la red</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="133"/>
        <source>Always Use Mythtranscode</source>
        <translation>Siempre Usar Mythtranscode</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="136"/>
        <source>If set mpeg2 files will always be passed though mythtranscode to clean up any errors. May help to fix some audio problems. Ignored if &apos;Use ProjectX&apos; is set.</source>
        <translation>Si se activa, los archivos mpeg2 serán tratados por mythtranscode para eliminar cualquier error. Puede ayudar a resolver algunos problemas de audio. Se ignora al activar &apos;Usar ProjectX&apos;.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="148"/>
        <source>Use ProjectX</source>
        <translation>Usar ProjectX</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="151"/>
        <source>If set ProjectX will be used to cut commercials and split mpeg2 files instead of mythtranscode and mythreplex.</source>
        <translation>Si se activa, se usará Project X para cortar anuncios y dividir archivos mpeg2 en vez de mythtranscode y mythreplex.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="162"/>
        <source>Use FIFOs</source>
        <translation>Usar FIFOs</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="165"/>
        <source>The script will use FIFOs to pass the output of mplex into dvdauthor rather than creating intermediate files. Saves time and disk space during multiplex operations but not supported on Windows platform</source>
        <translation>El guión utilizará FIFOs para pasar la salida de mplex a dvdauthor en vez de crear archivos intermedios. Ahorra tiempo y espacio de disco durante las operaciones de combinación pero no se admite en la plataforma Windows</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="178"/>
        <source>Add Subtitles</source>
        <translation>Añadir Subtítulos</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="181"/>
        <source>If available this option will add subtitles to the final DVD. Requires &apos;Use ProjectX&apos; to be on.</source>
        <translation>Si está disponible, esta opción añadirá subtítulos al DVD final. Requiere que &apos;Usar ProjectX&apos; esté activada.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="191"/>
        <source>Main Menu Aspect Ratio</source>
        <translation>Relación de Aspecto del Menú Principal</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="193"/>
        <location filename="../mytharchive/archivesettings.cpp" line="209"/>
        <source>4:3</source>
        <comment>Aspect ratio</comment>
        <translation>4:3</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="194"/>
        <location filename="../mytharchive/archivesettings.cpp" line="210"/>
        <source>16:9</source>
        <comment>Aspect ratio</comment>
        <translation>16:9</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="198"/>
        <source>Aspect ratio to use when creating the main menu.</source>
        <translation>Relación de aspecto a usar al crear el menú principal.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="207"/>
        <source>Chapter Menu Aspect Ratio</source>
        <translation>Relación de Aspecto del Menú de Capítulos</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="211"/>
        <location filename="../mytharchive/archivesettings.cpp" line="220"/>
        <source>Video</source>
        <translation>Vídeo</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="216"/>
        <source>Aspect ratio to use when creating the chapter menu. &apos;%1&apos; means use the same aspect ratio as the associated video.</source>
        <extracomment>%1 is the translation of the &quot;Video&quot; combo box choice</extracomment>
        <translation>Relación de aspecto a usar al crear el menú de capítulos. &apos;%1&apos; significa usar la misma relación de aspecto que el vídeo asociado.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="227"/>
        <source>Date format</source>
        <translation>Formato de fecha</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="230"/>
        <source>Samples are shown using today&apos;s date.</source>
        <translation>Los ejemplos se muestran con la fecha de hoy.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="236"/>
        <source>Samples are shown using tomorrow&apos;s date.</source>
        <translation>Los ejemplos se muestran con la fecha de mañana.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="254"/>
        <source>Your preferred date format to use on DVD menus. %1</source>
        <extracomment>%1 gives additional info on the date used</extracomment>
        <translation>Su formato de fecha preferido a usar en los menús del DVD. %1</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="263"/>
        <source>Time format</source>
        <translation>Formato de hora</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="270"/>
        <source>Your preferred time format to display on DVD menus. You must choose a format with &quot;AM&quot; or &quot;PM&quot; in it, otherwise your time display will be 24-hour or &quot;military&quot; time.</source>
        <translation>Tu formato de fecha preferido para mostrar en los menús del DVD. Debes elegir entre un formato con &quot;AM&quot; o &quot;PM&quot;; si no, el tiempo se mostrará en formato de 24horas u hora &quot;militar&quot;.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="281"/>
        <source>Default Encoder Profile</source>
        <translation>Perfil del Codificador por Defecto</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="283"/>
        <source>HQ</source>
        <comment>Encoder profile</comment>
        <translation>HQ</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="284"/>
        <source>SP</source>
        <comment>Encoder profile</comment>
        <translation>SP</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="285"/>
        <source>LP</source>
        <comment>Encoder profile</comment>
        <translation>LP</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="286"/>
        <source>EP</source>
        <comment>Encoder profile</comment>
        <translation>EP</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="290"/>
        <source>Default encoding profile to use if a file needs re-encoding.</source>
        <translation>Perfil de codificación a usar por defecto si un archivo necesita recodificación.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="299"/>
        <source>mplex Command</source>
        <translation>Comando mplex</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="303"/>
        <source>Command to run mplex</source>
        <translation>Comando para ejecutar mplex</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="312"/>
        <source>dvdauthor command</source>
        <translation>Comando dvdauthor</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="316"/>
        <source>Command to run dvdauthor.</source>
        <translation>Comando para ejecutar dvdauthor.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="325"/>
        <source>mkisofs command</source>
        <translation>Comando mkisofs</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="329"/>
        <source>Command to run mkisofs. (Used to create ISO images)</source>
        <translation>Comando para ejecutar mkisofs. (Se usa para crear imágenes ISO)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="338"/>
        <source>growisofs command</source>
        <translation>Comando growisofs</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="342"/>
        <source>Command to run growisofs. (Used to burn DVDs)</source>
        <translation>Orden para ejecutar growisofs. (Se usa para grabar DVDs)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="351"/>
        <source>M2VRequantiser command</source>
        <translation>Orden M2VRequantiser</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="355"/>
        <source>Command to run M2VRequantiser. Optional - leave blank if you don&apos;t have M2VRequantiser installed.</source>
        <translation>Orden para ejecutar M2VRequantiser. Opcional - déjelo vacío si no tiene instalado M2VRequantiser.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="365"/>
        <source>jpeg2yuv command</source>
        <translation>Comando jpeg2yuv</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="369"/>
        <source>Command to run jpeg2yuv. Part of mjpegtools package</source>
        <translation>Comando para ejecutar jpeg2yuv. Forma parte del paquete mjpegtools</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="378"/>
        <source>spumux command</source>
        <translation>Comando spumux</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="382"/>
        <source>Command to run spumux. Part of dvdauthor package</source>
        <translation>Comando para ejecutar spumux. Parte del paquete dvdauthor</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="391"/>
        <source>mpeg2enc command</source>
        <translation>Comando mpeg2enc</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="395"/>
        <source>Command to run mpeg2enc. Part of mjpegtools package</source>
        <translation>Comando para ejecutar mpeg2enc. Parte del paquete mjpegtools</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="404"/>
        <source>projectx command</source>
        <translation>Comando ProjectX</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="408"/>
        <source>Command to run ProjectX. Will be used to cut commercials and split mpegs files instead of mythtranscode and mythreplex.</source>
        <translation>Comando para ejecutar ProjectX. Se usará para cortar anuncios y dividir ficheros mpeg en vez de mythtranscode y mythreplex.</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="417"/>
        <source>MythArchive Settings</source>
        <translation>Configuración de MythArchive</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="433"/>
        <source>DVD Menu Settings</source>
        <translation>Configuración del Menú de DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/archivesettings.cpp" line="441"/>
        <source>MythArchive External Commands</source>
        <translation>Comandos externos de MythArchive</translation>
    </message>
</context>
<context>
    <name>BurnMenu</name>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1096"/>
        <source>Cannot burn a DVD.
The last run failed to create a DVD.</source>
        <translation>No se pudo grabar el DVD.
La última ejecución no logró crear un DVD.</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1102"/>
        <location filename="../mytharchive/mythburn.cpp" line="1114"/>
        <source>Burn DVD</source>
        <translation>Grabar DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1103"/>
        <source>
Place a blank DVD in the drive and select an option below.</source>
        <translation>
Introduzca un DVD virgen en la unidad y elija una de las siguientes opciones.</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1115"/>
        <source>Burn DVD Rewritable</source>
        <translation>Grabar DVD Reescribible</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1116"/>
        <source>Burn DVD Rewritable (Force Erase)</source>
        <translation>Grabar DVD Reescribible (Forzar Borrado)</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="1170"/>
        <source>It was not possible to run mytharchivehelper to burn the DVD.</source>
        <translation>No fue posible ejecutar mytharchivehelper para grabar el DVD.</translation>
    </message>
</context>
<context>
    <name>BurnThemeUI</name>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="5"/>
        <source>Has an intro and contains a main menu with 4 recordings per page. Does not have a chapter selection submenu.</source>
        <translation>Posee una introducción y contiene un menú principal con 4 grabaciones por página. No posee un submenú de selección de capítulos.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="6"/>
        <source>Has an intro and contains a summary main menu with 10 recordings per page. Does not have a chapter selection submenu, recording titles, dates or category.</source>
        <translation>Posee una introducción y contiene un menú principal resumido con 10 grabaciones por página. No posee un submenú de selección de capítulos, títulos de grabación, fechas o categorías.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="7"/>
        <source>Has an intro and contains a main menu with 6 recordings per page. Does not have a scene selection submenu.</source>
        <translation>Posee una introducción y contiene un menú principal con 6 grabaciones por página. No posee un submenú de selección de escenas.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="8"/>
        <source>Has an intro and contains a main menu with 3 recordings per page and a scene selection submenu with 8 chapters points. Shows a program details page before each recording.</source>
        <translation>Posee una introducción y contiene un menú principal con 3 grabaciones por página y un submenú de selección de escenas con 8 puntos de capítulo. Muestra una página con detalles de los programas antes de cada grabación.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="9"/>
        <source>Has an intro and contains a main menu with 3 recordings per page and a scene selection submenu with 8 chapters points. Shows a program details page before each recording. Uses animated thumb images.</source>
        <translation>Posee una introducción y contiene un menú principal con 3 grabaciones por página y un submenú de selección de escenas con 8 puntos de capítulo. Muestra una página con detalles de los programas antes de cada grabación. Utiliza miniaturas animadas.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="10"/>
        <source>Has an intro and contains a main menu with 3 recordings per page and a scene selection submenu with 8 chapters points.</source>
        <translation>Posee una introducción y contiene un menú principal con 3 grabaciones por página y un submenú de selección de escenas con 8 puntos de capítulo.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="11"/>
        <source>Has an intro and contains a main menu with 3 recordings per page and a scene selection submenu with 8 chapters points. All the thumb images are animated.</source>
        <translation>Posee una introducción y contiene un menú principal con 3 grabaciones por página y un submenú de selección de escenas con 8 puntos de capítulo. Todas las miniaturas son animadas.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="12"/>
        <source>Creates an auto play DVD with no menus. Shows an intro movie then for each title shows a details page followed by the video in sequence.</source>
        <translation>Crea un DVD autorreproducible sin menús. Muestra un vídeo de introducción y luego, para cada título, una página de detalles seguida de la secuencia inicial del vídeo.</translation>
    </message>
    <message>
        <location filename="../mythburn/themes/burnthemestrings.h" line="13"/>
        <source>Creates an auto play DVD with no menus and no intro.</source>
        <translation>Crea un DVD autorreproducible sin menús ni introducción.</translation>
    </message>
</context>
<context>
    <name>DVDThemeSelector</name>
    <message>
        <location filename="../mytharchive/themeselector.cpp" line="205"/>
        <location filename="../mytharchive/themeselector.cpp" line="217"/>
        <source>No theme description file found!</source>
        <translation>¡No se encontró un archivo con la descripción del tema!</translation>
    </message>
    <message>
        <location filename="../mytharchive/themeselector.cpp" line="230"/>
        <source>Empty theme description!</source>
        <translation>¡Descripción del tema vacía!</translation>
    </message>
    <message>
        <location filename="../mytharchive/themeselector.cpp" line="235"/>
        <source>Unable to open theme description file!</source>
        <translation>¡No fue posible abrir el archivo de descripción del tema!</translation>
    </message>
</context>
<context>
    <name>EditMetadataDialog</name>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>OK</source>
        <translation type="vanished">OK</translation>
    </message>
</context>
<context>
    <name>ExportNative</name>
    <message>
        <source>Finish</source>
        <translation type="vanished">Terminar</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Add Recording</source>
        <translation type="vanished">Añadir Grabación</translation>
    </message>
    <message>
        <source>Add Video</source>
        <translation type="vanished">Añadir Video</translation>
    </message>
    <message>
        <location filename="../mytharchive/exportnative.cpp" line="199"/>
        <source>You need to add at least one item to archive!</source>
        <translation>¡Necesitas añadir al menos un ítem para archivar!</translation>
    </message>
    <message>
        <location filename="../mytharchive/exportnative.cpp" line="351"/>
        <source>Remove Item</source>
        <translation>Eliminar Elemento</translation>
    </message>
    <message>
        <location filename="../mytharchive/exportnative.cpp" line="443"/>
        <source>It was not possible to create the DVD. An error occured when running the scripts</source>
        <translation>No fue posible crear el DVD. Ocurrió un error al ejecutar los guiones</translation>
    </message>
    <message>
        <location filename="../mytharchive/exportnative.cpp" line="479"/>
        <source>You don&apos;t have any videos!</source>
        <translation>¡No tienes ningún video!</translation>
    </message>
    <message>
        <location filename="../mytharchive/exportnative.cpp" line="344"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
</context>
<context>
    <name>FileSelector</name>
    <message>
        <source>OK</source>
        <translation type="vanished">OK</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Back</source>
        <translation type="vanished">Atrás</translation>
    </message>
    <message>
        <source>Home</source>
        <translation type="vanished">Inicio</translation>
    </message>
    <message>
        <location filename="../mytharchive/fileselector.cpp" line="282"/>
        <source>The selected item is not a directory!</source>
        <translation>¡El ítem seleccionado no es un directorio!</translation>
    </message>
    <message>
        <location filename="../mytharchive/fileselector.cpp" line="61"/>
        <source>Find File</source>
        <translation>Buscar Archivo</translation>
    </message>
    <message>
        <location filename="../mytharchive/fileselector.cpp" line="64"/>
        <source>Find Directory</source>
        <translation>Buscar Directorio</translation>
    </message>
    <message>
        <location filename="../mytharchive/fileselector.cpp" line="67"/>
        <source>Find Files</source>
        <translation>Buscar Archivos</translation>
    </message>
</context>
<context>
    <name>ImportNative</name>
    <message>
        <source>Finish</source>
        <translation type="vanished">Terminar</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>You need to select a valid chanID!</source>
        <translation type="vanished">¡Debe seleccionar un ID de canal válido!</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="395"/>
        <source>You need to select a valid channel id!</source>
        <translation>¡Debe seleccionar un ID de canal válido!</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="426"/>
        <source>It was not possible to import the Archive.  An error occured when running &apos;mytharchivehelper&apos;</source>
        <translation>No fue posible importar el Archivo.  Ocurrió un error al ejecutar &apos;mytharchivehelper&apos;</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="556"/>
        <source>Select a channel id</source>
        <translation>Seleccionar ID de canal</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="582"/>
        <source>Select a channel number</source>
        <translation>Seleccionar un número de canal</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="608"/>
        <source>Select a channel name</source>
        <translation>Seleccionar un nombre de canal</translation>
    </message>
    <message>
        <source>Select a ChanID</source>
        <translation type="vanished">Seleccionar ID de Canal</translation>
    </message>
    <message>
        <source>Select a ChanNo</source>
        <translation type="vanished">Seleccionar Nº Canal</translation>
    </message>
    <message>
        <source>Select a Channel Name</source>
        <translation type="vanished">Seleccionar Nombre de Canal</translation>
    </message>
    <message>
        <location filename="../mytharchive/importnative.cpp" line="634"/>
        <source>Select a Callsign</source>
        <translation>Seleccionar ID de Emisora</translation>
    </message>
</context>
<context>
    <name>LogViewer</name>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Update</source>
        <translation type="vanished">Actualizar</translation>
    </message>
    <message>
        <source>Exit</source>
        <translation type="vanished">Salir</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="354"/>
        <source>Show Progress Log</source>
        <translation>Mostrar Historial de Progreso</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="355"/>
        <source>Show Full Log</source>
        <translation>Mostrar Historial Completo</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="350"/>
        <source>Don&apos;t Auto Update</source>
        <translation>No Actualizar Automáticamente</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="78"/>
        <source>Cannot find any logs to show!</source>
        <translation>¡No pudo encontrarse ningún registro para mostrar!</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="201"/>
        <source>Background creation has been asked to stop.
This may take a few minutes.</source>
        <translation>Se ha solicitado detener la creación en segundo plano.
Esto puede tardar unos minutos.</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="352"/>
        <source>Auto Update</source>
        <translation>Actualizar Automáticamente</translation>
    </message>
    <message>
        <location filename="../mytharchive/logviewer.cpp" line="342"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
</context>
<context>
    <name>MythBurn</name>
    <message>
        <source>Finish</source>
        <translation type="vanished">Terminar</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Add Recording</source>
        <translation type="vanished">Añadir Grabación</translation>
    </message>
    <message>
        <source>Add Video</source>
        <translation type="vanished">Añadir Video</translation>
    </message>
    <message>
        <source>Add File</source>
        <translation type="vanished">Añadir Archivo</translation>
    </message>
    <message>
        <source>Using Cutlist</source>
        <translation type="vanished">Usando Lista de Cortes</translation>
    </message>
    <message>
        <source>Not Using Cutlist</source>
        <translation type="vanished">Ignorando Lista de Cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="320"/>
        <location filename="../mytharchive/mythburn.cpp" line="442"/>
        <source>Using Cut List</source>
        <translation>Usando lista de cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="325"/>
        <location filename="../mytharchive/mythburn.cpp" line="447"/>
        <source>Not Using Cut List</source>
        <translation>Ignorando lista de cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="331"/>
        <location filename="../mytharchive/mythburn.cpp" line="453"/>
        <source>No Cut List</source>
        <translation>Sin Lista de Cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="342"/>
        <source>You need to add at least one item to archive!</source>
        <translation>¡Necesitas añadir al menos un ítem para archivar!</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="390"/>
        <source>Retrieving File Information. Please Wait...</source>
        <translation>Recuperando Información de Archivo. Por favor, Espere...</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="456"/>
        <source>Encoder: </source>
        <translation>Codificador:</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="768"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="779"/>
        <source>Don&apos;t Use Cut List</source>
        <translation>No usar lista de cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="784"/>
        <source>Use Cut List</source>
        <translation>Usar lista de cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="969"/>
        <source>You don&apos;t have any videos!</source>
        <translation>¡No tienes ningún video!</translation>
    </message>
    <message>
        <source>Don&apos;t Use Cutlist</source>
        <translation type="vanished">Ignorar Lista de Cortes</translation>
    </message>
    <message>
        <source>Use Cutlist</source>
        <translation type="vanished">Usar Lista de Cortes</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="789"/>
        <source>Remove Item</source>
        <translation>Eliminar Elemento</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="790"/>
        <source>Edit Details</source>
        <translation>Editar Detalles</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="791"/>
        <source>Change Encoding Profile</source>
        <translation>Cambiar Perfil de Codificación</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="792"/>
        <source>Edit Thumbnails</source>
        <translation>Editar Miniaturas</translation>
    </message>
    <message>
        <location filename="../mytharchive/mythburn.cpp" line="927"/>
        <source>It was not possible to create the DVD.  An error occured when running the scripts</source>
        <translation>No fue posible crear el DVD. Ha ocurrido un error al ejecutar los scripts</translation>
    </message>
</context>
<context>
    <name>MythControls</name>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="334"/>
        <source>Toggle use cut list state for selected program</source>
        <translation>Activar/desactivar el uso de la lista de cortes para el programa seleccionado</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="337"/>
        <source>Create DVD</source>
        <translation>Crear DVD</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="339"/>
        <source>Create Archive</source>
        <translation>Crear Archivo</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="341"/>
        <source>Import Archive</source>
        <translation>Importar Archivo</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="343"/>
        <source>View Archive Log</source>
        <translation>Ver el Registro de Archivo</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="345"/>
        <source>Play Created DVD</source>
        <translation>Reproducir el DVD Creado</translation>
    </message>
    <message>
        <location filename="../mytharchive/mytharchive.cpp" line="347"/>
        <source>Burn DVD</source>
        <translation>Grabar DVD</translation>
    </message>
</context>
<context>
    <name>ProfileDialog</name>
    <message>
        <source>Ok</source>
        <translation type="vanished">Ok</translation>
    </message>
</context>
<context>
    <name>QObject</name>
    <message>
        <source>Myth Archive Temp Directory</source>
        <translation type="vanished">Directorio Temporal de MythArchive</translation>
    </message>
    <message>
        <source>Myth Archive Share Directory</source>
        <translation type="vanished">Directorio Compartido de MythArchive</translation>
    </message>
    <message>
        <source>Location where MythArchive stores its scripts, intro movies and theme files</source>
        <translation type="vanished">Lugar donde MythArchive almacena sus scripts, películas de intro y archivos de temas</translation>
    </message>
    <message>
        <source>Video format</source>
        <translation type="vanished">Formato de video</translation>
    </message>
    <message>
        <source>Video format for DVD recordings, PAL or NTSC.</source>
        <translation type="vanished">Formato de video para grabaciones DVD, PAL o NTSC.</translation>
    </message>
    <message>
        <source>File Selector Filter</source>
        <translation type="vanished">Filtro Selector de Archivos</translation>
    </message>
    <message>
        <source>The file name filter to use in the file selector.</source>
        <translation type="vanished">El filtro de nombres de archivo a usar en el selector.</translation>
    </message>
    <message>
        <source>Location of DVD</source>
        <translation type="vanished">Dispositivo de DVD</translation>
    </message>
    <message>
        <source>Which DVD drive to use when burning discs.</source>
        <translation type="vanished">Qué unidad DVD usar para grabar discos.</translation>
    </message>
    <message>
        <source>FFmpeg Command</source>
        <translation type="vanished">Comando FFmpeg</translation>
    </message>
    <message>
        <source>Command to run FFmpeg.</source>
        <translation type="vanished">Comando para ejecutar FFmpeg.</translation>
    </message>
    <message>
        <source>mplex Command</source>
        <translation type="vanished">Comando mplex</translation>
    </message>
    <message>
        <source>Command to run mplex</source>
        <translation type="vanished">Comando para ejecutar mplex</translation>
    </message>
    <message>
        <source>dvdauthor command</source>
        <translation type="vanished">Comando dvdauthor</translation>
    </message>
    <message>
        <source>Command to run dvdauthor.</source>
        <translation type="vanished">Comando para ejecutar dvdauthor.</translation>
    </message>
    <message>
        <source>mkisofs command</source>
        <translation type="vanished">Comando mkisofs</translation>
    </message>
    <message>
        <source>Command to run mkisofs. (Used to create ISO images)</source>
        <translation type="vanished">Comando para ejecutar mkisofs. (Se usa para crear imágenes ISO)</translation>
    </message>
    <message>
        <source>growisofs command</source>
        <translation type="vanished">Comando growisofs</translation>
    </message>
    <message>
        <source>Command to run growisofs. (Used to burn DVD&apos;s)</source>
        <translation type="vanished">Comando para ejecutar growisofs. (Se usa para grabar DVDs)</translation>
    </message>
    <message>
        <source>tcrequant command</source>
        <translation type="vanished">Comando tcrequant</translation>
    </message>
    <message>
        <source>Command to run tcrequant (Part of transcode package). Optional - leave blank if you don&apos;t have the transcode package installed.</source>
        <translation type="vanished">Comando para ejecutar tcrequant (Parte del paquete transcode). Opcional - déjelo vacío si no tiene instalado el paquete transcode.</translation>
    </message>
    <message>
        <source>spumux command</source>
        <translation type="vanished">Comando spumux</translation>
    </message>
    <message>
        <source>Command to run spumux. Part of dvdauthor package</source>
        <translation type="vanished">Comando para ejecutar spumux. Parte del paquete dvdauthor</translation>
    </message>
    <message>
        <source>mpeg2enc command</source>
        <translation type="vanished">Comando mpeg2enc</translation>
    </message>
    <message>
        <source>Command to run mpeg2enc. Part of mjpegtools package</source>
        <translation type="vanished">Comando para ejecutar mpeg2enc. Parte del paquete mjpegtools</translation>
    </message>
    <message>
        <source>MythArchive Settings</source>
        <translation type="vanished">Configuración de MythArchive</translation>
    </message>
    <message>
        <source>MythArchive External Commands (1)</source>
        <translation type="vanished">Comandos Externos de MythArchive (1)</translation>
    </message>
    <message>
        <source>MythArchive External Commands (2)</source>
        <translation type="vanished">Comandos Externos de MythArchive (2)</translation>
    </message>
    <message>
        <source>Background creation has been asked to stop.
This may take a few minutes.</source>
        <translation type="vanished">Se ha solicitado detener la creación en segundo plano.
Esto puede tardar unos minutos.</translation>
    </message>
    <message>
        <source>Location where MythArchive should create its temporory work files. LOTS of free space required here.</source>
        <translation type="vanished">Lugar donde MythArchive creará sus archivos temporales de trabajo. Se requiere MUCHO espacio libre.</translation>
    </message>
    <message>
        <source>Always Encode to AC3</source>
        <translation type="vanished">Siempre Codificar en AC3</translation>
    </message>
    <message>
        <source>If set audio tracks will always be re-encoded to AC3 for better compatibility with DVD players in NTSC countries.</source>
        <translation type="vanished">Si se activa, las pistas de sonido se recodificarán siempre a AC3 para una mejor compatibilidad con reproductores DVD de países NTSC.</translation>
    </message>
    <message>
        <source>Copy remote files</source>
        <translation type="vanished">Copiar ficheros remotos</translation>
    </message>
    <message>
        <source>If set files on remote filesystems will be copied over to the local filesystem before processing. Speeds processing and reduces bandwidth on the network</source>
        <translation type="vanished">Si se activa, los archivos remotos se copiarán al sistema de archivos local antes de procesarlos. Acelera el procesado y reduce el ancho de banda de la red</translation>
    </message>
    <message>
        <source>Always Use Mythtranscode</source>
        <translation type="vanished">Siempre Usar Mythtranscode</translation>
    </message>
    <message>
        <source>Use FIFOs</source>
        <translation type="vanished">Usar FIFOs</translation>
    </message>
    <message>
        <source>Main Menu Aspect Ratio</source>
        <translation type="vanished">Relación de Aspecto del Menú Principal</translation>
    </message>
    <message>
        <source>Aspect ratio to use when creating the main menu.</source>
        <translation type="vanished">Relación de aspecto a usar al crear el menú principal.</translation>
    </message>
    <message>
        <source>Chapter Menu Aspect Ratio</source>
        <translation type="vanished">Relación de Aspecto del Menú de Capítulos</translation>
    </message>
    <message>
        <source>Aspect ratio to use when creating the chapter menu. Video means use the same aspect ratio as the associated video.</source>
        <translation type="vanished">Relación de aspecto a usar al crear el menú de capítulos. Video significa usar la misma relación de aspecto que el video asociado.</translation>
    </message>
    <message>
        <source>MythArchive Settings (2)</source>
        <translation type="vanished">Configuración de MythArchive (2)</translation>
    </message>
    <message>
        <source>DVD Drive Write Speed</source>
        <translation type="vanished">Velocidad de Escritura de la Unidad DVD</translation>
    </message>
    <message>
        <source>This is the write speed to use when burning a DVD. Set to 0 to allow growisofs to choose the fastest available speed.</source>
        <translation type="vanished">Velocidad de escritura al grabar un DVD. Seleccionar 0 permite a growisofs elegir la velocidad más rápida disponible.</translation>
    </message>
    <message>
        <source>Command to play DVD</source>
        <translation type="vanished">Comando para reproducir un DVD</translation>
    </message>
    <message>
        <source>Command to run when test playing a created DVD. &apos;Internal&apos; will use the internal MythTV player. %f will be replaced with the path to the created DVD structure eg. &apos;xine -pfhq --no-splash dvd:/%f&apos;.</source>
        <translation type="vanished">Comando a ejecutar cuando se prueba un DVD creado. &apos;Internal&apos; utilizará el reproductor interno de MythTV. %f se sustituirá por la ruta de la estructura del DVD creado ej: &apos;xine -pfhq --no-splash dvd:/%f&apos;.</translation>
    </message>
    <message>
        <source>If set mpeg2 files will always be passed though mythtranscode to clean up any errors. May help to fix some audio problems. Ignored if &apos;Use ProjectX&apos; is set.</source>
        <translation type="vanished">Si se activa, los archivos mpeg2 serán tratados por mythtranscode para eliminar cualquier error. Puede ayudar a resolver algunos problemas de audio. Se ignora al activar &apos;Usar ProjectX&apos;.</translation>
    </message>
    <message>
        <source>Use ProjectX</source>
        <translation type="vanished">Usar ProjectX</translation>
    </message>
    <message>
        <source>If set ProjectX will be used to cut commercials and split mpeg2 files instead of mythtranscode and mythreplex.</source>
        <translation type="vanished">Si se activa, se usará Project X para cortar anuncios y dividir archivos mpeg2 en vez de mythtranscode y mythreplex.</translation>
    </message>
    <message>
        <source>The script will use FIFOs to pass the output of mplex into dvdauthor rather than creating intermediate files. Saves time and disk space during multiplex operations but not  supported on Windows platform</source>
        <translation type="vanished">El script usará FIFOs para pasar la salida de mplex a dvdauthor en vez de crear archivos intermedios. Ahorra tiempo y espacio en disco durante las operaciones de concentración pero no se incluye en los sistemas Windows</translation>
    </message>
    <message>
        <source>Add Subtitles</source>
        <translation type="vanished">Añadir Subtítulos</translation>
    </message>
    <message>
        <source>If available this option will add subtitles to the final DVD. Requires &apos;Use ProjectX&apos; to be on.</source>
        <translation type="vanished">Si está disponible, esta opción añadirá subtítulos al DVD final. Requiere que &apos;Usar ProjectX&apos; esté activada.</translation>
    </message>
    <message>
        <source>Date format</source>
        <translation type="vanished">Formato de fecha</translation>
    </message>
    <message>
        <source>Samples are shown using today&apos;s date.</source>
        <translation type="vanished">Los ejemplos se muestran con la fecha de hoy.</translation>
    </message>
    <message>
        <source>Samples are shown using tomorrow&apos;s date.</source>
        <translation type="vanished">Los ejemplos se muestran con la fecha de mañana.</translation>
    </message>
    <message>
        <source>Your preferred date format to use on DVD menus.</source>
        <translation type="vanished">Tu formato de fecha preferido para usar en los menús del DVD.</translation>
    </message>
    <message>
        <source>Time format</source>
        <translation type="vanished">Formato de hora</translation>
    </message>
    <message>
        <source>Your preferred time format to display on DVD menus. You must choose a format with &quot;AM&quot; or &quot;PM&quot; in it, otherwise your time display will be 24-hour or &quot;military&quot; time.</source>
        <translation type="vanished">Tu formato de fecha preferido para mostrar en los menús del DVD. Debes elegir entre un formato con &quot;AM&quot; o &quot;PM&quot;; si no, el tiempo se mostrará en formato de 24horas u hora &quot;militar&quot;.</translation>
    </message>
    <message>
        <source>Default Encoder Profile</source>
        <translation type="vanished">Perfil del Codificador por Defecto</translation>
    </message>
    <message>
        <source>Default encoding profile to use if a file needs re-encoding.</source>
        <translation type="vanished">Perfil de codificación a usar por defecto si un archivo necesita recodificación.</translation>
    </message>
    <message>
        <source>jpeg2yuv command</source>
        <translation type="vanished">Comando jpeg2yuv</translation>
    </message>
    <message>
        <source>Command to run jpeg2yuv. Part of mjpegtools package</source>
        <translation type="vanished">Comando para ejecutar jpeg2yuv. Forma parte del paquete mjpegtools</translation>
    </message>
    <message>
        <source>projectx command</source>
        <translation type="vanished">Comando ProjectX</translation>
    </message>
    <message>
        <source>Command to run ProjectX. Will be used to cut commercials and split mpegs files instead of mythtranscode and mythreplex.</source>
        <translation type="vanished">Comando para ejecutar ProjectX. Se usará para cortar anuncios y dividir ficheros mpeg en vez de mythtranscode y mythreplex.</translation>
    </message>
    <message>
        <source>DVD Menu Settings</source>
        <translation type="vanished">Configuración del Menú de DVD</translation>
    </message>
    <message>
        <source>Cannot find the MythArchive work directory.
Have you set the correct path in the settings?</source>
        <translation type="vanished">No se encuentra el directorio de trabajo de MythArchive.
¿Has seleccionado la ruta correcta en la configuración?</translation>
    </message>
    <message>
        <source>OK</source>
        <translation type="vanished">OK</translation>
    </message>
    <message>
        <source>It was not possible to create the DVD. An error occured when running the scripts</source>
        <translation type="vanished">No fue posible crear el DVD. Ocurrió un error al ejecutar los guiones</translation>
    </message>
    <message>
        <source>Cannot find any logs to show!</source>
        <translation type="vanished">¡No pudo encontrarse ningún registro para mostrar!</translation>
    </message>
    <message>
        <source>Found a lock file but the owning process isn&apos;t running!
Removing stale lock file.</source>
        <translation type="vanished">¡Se encontró un fichero de bloqueo pero su proceso propietario no está ejecutándose!
Eliminando el fichero de bloqueo abandonado.</translation>
    </message>
    <message>
        <source>Last run did not create a playable DVD.</source>
        <translation type="vanished">La última ejecución no creó un DVD reproducible.</translation>
    </message>
    <message>
        <source>Last run failed to create a DVD.</source>
        <translation type="vanished">La última ejecución no logró crear un DVD.</translation>
    </message>
    <message>
        <source>You don&apos;t have any videos!</source>
        <translation type="vanished">¡No tienes ningún video!</translation>
    </message>
    <message>
        <source>Cannot burn a DVD.
The last run failed to create a DVD.</source>
        <translation type="vanished">No se pudo grabar el DVD.
La última ejecución no logró crear un DVD.</translation>
    </message>
    <message>
        <source>Burn DVD</source>
        <translation type="vanished">Grabar DVD</translation>
    </message>
    <message>
        <source>
Place a blank DVD in the drive and select an option below.</source>
        <translation type="vanished">Introduce un DVD virgen en la unidad y elija una opción de las siguientes.</translation>
    </message>
    <message>
        <source>Burn DVD Rewritable</source>
        <translation type="vanished">Grabar DVD Reescribible</translation>
    </message>
    <message>
        <source>Burn DVD Rewritable (Force Erase)</source>
        <translation type="vanished">Grabar DVD Reescribible (Forzar Borrado)</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>It was not possible to run mytharchivehelper to burn the DVD.</source>
        <translation type="vanished">No fue posible ejecutar mytharchivehelper para grabar el DVD.</translation>
    </message>
</context>
<context>
    <name>RecordingSelector</name>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="109"/>
        <source>Retrieving Recording List.
Please Wait...</source>
        <translation>Recuperando la lista de grabaciones.
Por favor, espere...</translation>
    </message>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="190"/>
        <source>Clear All</source>
        <translation>Desmarcar Todas</translation>
    </message>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="191"/>
        <source>Select All</source>
        <translation>Seleccionar Todas</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>OK</source>
        <translation type="vanished">OK</translation>
    </message>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="88"/>
        <location filename="../mytharchive/recordingselector.cpp" line="375"/>
        <location filename="../mytharchive/recordingselector.cpp" line="480"/>
        <source>All Recordings</source>
        <translation>Todas las Grabaciones</translation>
    </message>
    <message>
        <source>Retrieving Recording List. Please Wait...</source>
        <translation type="vanished">Recuperando Lista de Grabaciones. Por favor, Espere...</translation>
    </message>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="133"/>
        <source>Either you don&apos;t have any recordings or no recordings are available locally!</source>
        <translation>¡No hay grabaciones o no están disponibles localmente!</translation>
    </message>
    <message>
        <location filename="../mytharchive/recordingselector.cpp" line="183"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
</context>
<context>
    <name>SelectDestination</name>
    <message>
        <source>Next</source>
        <translation type="vanished">Siguiente</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>Find...</source>
        <translation type="vanished">Buscar...</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="29"/>
        <source>Single Layer DVD</source>
        <translation>DVD Monocapa</translation>
    </message>
    <message>
        <source>Single Layer DVD (4482Mb)</source>
        <translation type="vanished">DVD Monocapa (4482Mb)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="33"/>
        <source>Dual Layer DVD</source>
        <translation>DVD de Doble Capa</translation>
    </message>
    <message>
        <source>Dual Layer DVD (8964Mb)</source>
        <translation type="vanished">DVD de Doble Capa (8964Mb)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="30"/>
        <source>Single Layer DVD (4,482 MB)</source>
        <translation>DVD monocapa (4482Mb)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="34"/>
        <source>Dual Layer DVD (8,964 MB)</source>
        <translation>DVD de doble capa (8964Mb)</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="37"/>
        <source>DVD +/- RW</source>
        <translation>DVD +/- RW</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="38"/>
        <source>Rewritable DVD</source>
        <translation>DVD Reescribible</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="41"/>
        <source>File</source>
        <translation>Archivo</translation>
    </message>
    <message>
        <location filename="../mytharchive/archiveutil.cpp" line="42"/>
        <source>Any file accessable from your filesystem.</source>
        <translation>Cualquier archivo accesible desde tu sistema de archivos.</translation>
    </message>
    <message>
        <location filename="../mytharchive/selectdestination.cpp" line="264"/>
        <location filename="../mytharchive/selectdestination.cpp" line="321"/>
        <source>Unknown</source>
        <translation>Desconocido</translation>
    </message>
</context>
<context>
    <name>ThemeSelector</name>
    <message>
        <source>Next</source>
        <translation type="vanished">Siguiente</translation>
    </message>
    <message>
        <source>Previous</source>
        <translation type="vanished">Anterior</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
</context>
<context>
    <name>ThemeUI</name>
    <message>
        <location filename="themestrings.h" line="221"/>
        <source>Select Destination</source>
        <translation>Seleccionar Destino</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="280"/>
        <source>description goes here.</source>
        <translation>la descripción va aquí.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="138"/>
        <source>Free Space:</source>
        <translation>Espacio Libre:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="13"/>
        <source>0.00Gb</source>
        <translation>0.00Gb</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="160"/>
        <source>Make ISO Image</source>
        <translation>Crear Imagen ISO</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="52"/>
        <source>Burn to DVD</source>
        <translation>Grabar en DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="135"/>
        <source>Force Overwrite of DVD-RW Media</source>
        <translation>Forzar Sobreescritura de DVD-RW</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="225"/>
        <source>Select Recordings</source>
        <translation>Seleccionar Grabaciones</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="241"/>
        <source>Show Recordings</source>
        <translation>Mostrar Grabaciones</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="123"/>
        <source>File Finder</source>
        <translation>Buscador de Archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="6"/>
        <source>%SIZE% ~ %PROFILE%</source>
        <translation>%SIZE% ~ %PROFILE%</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="9"/>
        <source>%size% (%profile%)</source>
        <oldsource>%date% / %profile%</oldsource>
        <translation>%size% (%profile%)</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="18"/>
        <source>&lt;-- Details</source>
        <translation>&lt;-- Detalles</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="19"/>
        <source>&lt;-- Main Menu</source>
        <translation>&lt;-- Menú principal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="26"/>
        <source>Add Recordings</source>
        <translation>Añadir grabaciones</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="28"/>
        <source>Add Videos</source>
        <translation>Añadir vídeos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="29"/>
        <source>Add a recording or video to archive.</source>
        <translation>Añadir una grabación o un vídeo para archivar.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="30"/>
        <source>Add a recording, video or file to archive.</source>
        <translation>Añadir una grabación, un vídeo o un archivo para archivar.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="32"/>
        <source>Archive</source>
        <translation>Archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="37"/>
        <source>Archive Item Details</source>
        <oldsource>Archive Callsign:</oldsource>
        <translation>Detalles del elemento del archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="39"/>
        <source>Archive Items</source>
        <oldsource>Archive Chan ID:</oldsource>
        <translation>Elementos para archivar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="40"/>
        <source>Archive Items to DVD</source>
        <oldsource>Archive Chan No:</oldsource>
        <translation>Archivar elementos en DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="36"/>
        <source>Archive Files</source>
        <translation>Archivar ficheros</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="45"/>
        <source>Archived Channel</source>
        <oldsource>Archive Item:</oldsource>
        <translation>Canal archivado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="41"/>
        <source>Archive Log Viewer</source>
        <translation>Visor del registro de archivado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="46"/>
        <source>Associate Channel</source>
        <translation>Asociar canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="49"/>
        <source>Burn</source>
        <translation>Grabar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="50"/>
        <source>Burn Created DVD</source>
        <translation>Grabar el DVD creado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="51"/>
        <source>Burn the last created archive to DVD</source>
        <translation>Grabar en DVD el último archivo creado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="53"/>
        <source>Burn to DVD:</source>
        <translation>Grabar en DVD:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="54"/>
        <source>CUTLIST</source>
        <translation>LISTA DE CORTES</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="57"/>
        <source>Callsign:  %1</source>
        <translation>ID de emisora:  %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="59"/>
        <source>Cancel Job</source>
        <translation>Cancelar trabajo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="61"/>
        <source>Chan. Id:</source>
        <translation>ID de canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="63"/>
        <source>Change</source>
        <translation>Cambiar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="67"/>
        <source>Channel ID:  %1</source>
        <translation>ID de canal:  %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="71"/>
        <source>Channel Number:  %1</source>
        <translation>Número de canal:  %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="74"/>
        <source>Chapter Menu --&gt;</source>
        <translation>Menú de capítulos --&gt;</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="76"/>
        <source>Chapters</source>
        <translation>Capítulos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="82"/>
        <source>Create ISO Image:</source>
        <translation>Crear imagen ISO:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="83"/>
        <source>Create a</source>
        <translation>Crear un</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="84"/>
        <source>Create a DVD of your videos</source>
        <translation>Crear un DVD con sus vídeos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="87"/>
        <source>Current Position:</source>
        <translation>Posición actual:</translation>
    </message>
    <message numerus="yes">
        <location filename="themestrings.h" line="91"/>
        <source>Current: %n</source>
        <translation>
            <numerusform>Actual: %n</numerusform>
            <numerusform>Actual: %n</numerusform>
        </translation>
    </message>
    <message>
        <location filename="themestrings.h" line="92"/>
        <source>DVD</source>
        <translation>DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="93"/>
        <source>DVD Media</source>
        <translation>Soporte DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="94"/>
        <source>DVD Menu</source>
        <translation>Menú del DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="96"/>
        <source>Date (time)</source>
        <translation>Fecha (hora)</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="99"/>
        <source>Destination Free Space:</source>
        <translation>Espacio libre en el destino:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="105"/>
        <source>Edit Archive item Information</source>
        <translation>Editar la información del elemento del archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="106"/>
        <source>Edit Details</source>
        <translation>Editar Detalles</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="107"/>
        <source>Edit Thumbnails</source>
        <translation>Editar Miniaturas</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="108"/>
        <source>Eject your</source>
        <translation>Expulsar su</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="110"/>
        <source>Encode your video</source>
        <translation>Codificar su vídeo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="111"/>
        <source>Encode your video to a file</source>
        <translation>Codificar su vídeo en un archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="112"/>
        <source>Encoded Size:</source>
        <translation>Tamaño codificado:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="114"/>
        <source>Encoding Profile</source>
        <translation>Perfil de codificación</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="116"/>
        <source>Error: %1</source>
        <translation>Error: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="118"/>
        <source>Export</source>
        <translation>Exportar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="119"/>
        <source>Export your</source>
        <translation>Exportar sus</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="120"/>
        <source>Export your videos</source>
        <translation>Exportar sus vídeos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="121"/>
        <source>File</source>
        <translation>Archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="122"/>
        <source>File Browser</source>
        <translation>Navegador de archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="126"/>
        <source>File...</source>
        <translation>Archivo...</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="157"/>
        <source>Main Menu</source>
        <oldsource>Filename:</oldsource>
        <translation>Menú principal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="128"/>
        <source>Filesize</source>
        <translation>Tamaño del archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="8"/>
        <source>%date% / %profile%</source>
        <translation>%date% / %profile%</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="33"/>
        <source>Archive Callsign:</source>
        <translation>ID de emisora del archivo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="34"/>
        <source>Archive Chan ID:</source>
        <translation>ID de canal del archivo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="35"/>
        <source>Archive Chan No:</source>
        <translation>N.º de canal del archivo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="38"/>
        <source>Archive Item:</source>
        <translation>Elemento del archivo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="42"/>
        <source>Archive Media</source>
        <translation>Soporte de archivado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="43"/>
        <source>Archive Name:</source>
        <translation>Nombre del archivo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="47"/>
        <source>Associated Channel</source>
        <translation>Canal asociado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="55"/>
        <source>Callsign</source>
        <translation>ID de emisora</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="65"/>
        <source>Channel ID</source>
        <translation>ID de canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="68"/>
        <source>Channel Name:</source>
        <translation>Nombre del canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="69"/>
        <source>Channel No</source>
        <translation>N.º de canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="75"/>
        <source>Chapter Menu:</source>
        <translation>Menú de capítulos:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="85"/>
        <source>Current Destination:</source>
        <translation>Destino actual:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="88"/>
        <source>Current Size:</source>
        <translation>Tamaño actual:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="89"/>
        <source>Current selected item size: %1</source>
        <translation>Tamaño del elemento seleccionado: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="90"/>
        <source>Current size: %1</source>
        <translation>Tamaño actual: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="98"/>
        <source>Destination</source>
        <translation>Destino</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="103"/>
        <source>Details:</source>
        <translation>Detalles:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="104"/>
        <source>Done</source>
        <translation>Hecho</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="113"/>
        <source>Encoder Profile:</source>
        <translation>Perfil del codificador:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="125"/>
        <source>File browser</source>
        <translation>Navegador de archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="127"/>
        <source>Filename:</source>
        <translation>Nombre de fichero:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="132"/>
        <source>Find Location</source>
        <translation>Buscar ubicación</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="134"/>
        <source>First, select the thumb image you want to change from the overview. Second, press the &apos;tab&apos; key to move to the select thumb frame button to change the image.</source>
        <translation>Primero, seleccione en la vista general la miniatura que desea cambiar. Después, pulse la tecla «tab» para ir al botón de selección de fotograma y cambiar la imagen.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="136"/>
        <source>Force Overwrite of DVD-RW Media:</source>
        <translation>Forzar la sobrescritura del soporte DVD-RW:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="140"/>
        <source>Import</source>
        <translation>Importar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="142"/>
        <source>Import an</source>
        <translation>Importar un</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="143"/>
        <source>Import recordings from a native archive</source>
        <translation>Importar grabaciones desde un archivo nativo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="144"/>
        <source>Import videos from an Archive</source>
        <translation>Importar vídeos desde un archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="146"/>
        <source>Intro --&gt;</source>
        <translation>Introducción --&gt;</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="147"/>
        <source>Intro:</source>
        <translation>Introducción:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="148"/>
        <source>Local Callsign:</source>
        <translation>ID de emisora local:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="149"/>
        <source>Local Chan ID:</source>
        <translation>ID de canal local:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="150"/>
        <source>Local Chan No:</source>
        <translation>N.º de canal local:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="152"/>
        <source>Local Name:</source>
        <translation>Nombre local:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="153"/>
        <source>Log</source>
        <translation>Registro</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="155"/>
        <source>Log viewer</source>
        <translation>Visor del registro</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="156"/>
        <source>MENU changes focus. Numbers 0-9 jump to that thumb image.
When the preview image has focus, UP/DOWN changes the seek amount, LEFT/RIGHT jumps forward/backward by the seek amount, and SELECT chooses the current preview image for the selected thumb image.</source>
        <translation>MENU cambia el foco. Los números 0-9 saltan a la miniatura correspondiente.
Cuando la vista previa tiene el foco, ARRIBA/ABAJO cambia la longitud del salto, IZQUIERDA/DERECHA salta hacia atrás/adelante esa longitud y SELECT elige la imagen actual de la vista previa para la miniatura seleccionada.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="158"/>
        <source>Main Menu:</source>
        <translation>Menú principal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="159"/>
        <source>Main menu</source>
        <translation>Menú principal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="161"/>
        <source>Make ISO image</source>
        <translation>Crear imagen ISO</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="162"/>
        <source>Make ISO image:</source>
        <translation>Crear imagen ISO:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="163"/>
        <source>Media</source>
        <translation>Soporte</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="165"/>
        <source>Metadata</source>
        <translation>Metadatos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="166"/>
        <source>Name</source>
        <translation>Nombre</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="168"/>
        <source>Name:  %1</source>
        <translation>Nombre:  %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="169"/>
        <source>Navigation</source>
        <translation>Navegación</translation>
    </message>
    <message numerus="yes">
        <location filename="themestrings.h" line="172"/>
        <source>New: %n</source>
        <translation>
            <numerusform>Nuevo: %n</numerusform>
            <numerusform>Nuevo: %n</numerusform>
        </translation>
    </message>
    <message>
        <location filename="themestrings.h" line="174"/>
        <source>No files are selected for DVD</source>
        <translation>No hay archivos seleccionados para el DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="177"/>
        <source>Not Applicable</source>
        <translation>No aplicable</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="178"/>
        <source>Not Available in this Theme</source>
        <translation>No disponible en este tema</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="179"/>
        <source>Not available in this theme</source>
        <translation>No disponible en este tema</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="184"/>
        <source>Original Size:</source>
        <translation>Tamaño original:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="186"/>
        <source>Overwrite DVD-RW Media:</source>
        <translation>Sobrescribir el soporte DVD-RW:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="188"/>
        <source>Parental Level</source>
        <translation>Nivel parental</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="189"/>
        <source>Parental Level:</source>
        <translation>Nivel parental:</translation>
    </message>
    <message numerus="yes">
        <location filename="themestrings.h" line="191"/>
        <source>Parental Level: %n</source>
        <translation>
            <numerusform>Nivel parental: %n</numerusform>
            <numerusform>Nivel parental: %n</numerusform>
        </translation>
    </message>
    <message>
        <location filename="themestrings.h" line="194"/>
        <source>Play the last created archive DVD</source>
        <translation>Reproducir el DVD del último archivo creado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="195"/>
        <source>Position View:</source>
        <translation>Vista de la posición:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="196"/>
        <source>Press &apos;left&apos; and &apos;right&apos; arrows to move through the frames. Press &apos;up&apos; and &apos;down&apos; arrows to change seek amount. Press &apos;select&apos; or &apos;enter&apos; key to lock the selected thumb image.</source>
        <translation>Pulse las flechas «izquierda» y «derecha» para moverse por los fotogramas. Pulse las flechas «arriba» y «abajo» para cambiar la longitud del salto. Pulse «select» o «intro» para fijar la miniatura seleccionada.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="198"/>
        <source>Preview</source>
        <translation>Previsualizar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="201"/>
        <source>Read video from data dvd or file</source>
        <translation>Leer vídeo desde un DVD de datos o un archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="203"/>
        <source>Recordings</source>
        <translation>Grabaciones</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="204"/>
        <source>Recordings group:</source>
        <translation>Grupo de grabaciones:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="206"/>
        <source>Save recordings and videos to a native archive</source>
        <translation>Guardar grabaciones y vídeos en un archivo nativo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="207"/>
        <source>Save recordings and videos to video DVD</source>
        <translation>Guardar grabaciones y vídeos en un DVD de vídeo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="209"/>
        <source>Search Chan ID</source>
        <translation>Buscar ID de canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="210"/>
        <source>Search Chan NO</source>
        <translation>Buscar n.º de canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="212"/>
        <source>Search Local</source>
        <translation>Búsqueda local</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="216"/>
        <source>Seek Amount:</source>
        <translation>Longitud del salto:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="217"/>
        <source>Seek amount:</source>
        <translation>Longitud del salto:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="220"/>
        <source>Select Channel</source>
        <translation>Seleccionar canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="224"/>
        <source>Select Files</source>
        <translation>Seleccionar archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="226"/>
        <source>Select Recordings for your archive or image</source>
        <translation>Seleccionar las grabaciones para su archivo o imagen</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="227"/>
        <source>Select Videos</source>
        <translation>Seleccionar Videos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="228"/>
        <source>Select a destination for your archive or image</source>
        <translation>Seleccionar un destino para su archivo o imagen</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="233"/>
        <source>Select thumb image:</source>
        <translation>Seleccionar miniatura:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="234"/>
        <source>Select your DVD menu theme</source>
        <translation>Seleccionar el tema del menú de su DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="235"/>
        <source>Selected Items to be archived</source>
        <translation>Elementos seleccionados para archivar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="236"/>
        <source>Selected Items to be burned</source>
        <translation>Elementos seleccionados para grabar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="237"/>
        <source>Selected recording item size: %1</source>
        <translation>Tamaño de la grabación seleccionada: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="238"/>
        <source>Selected video item size: %1</source>
        <translation>Tamaño del vídeo seleccionado: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="239"/>
        <source>Sep 13, 2004 11:00 pm (1h 15m)</source>
        <translation>13 sep 2004 23:00 (1h 15m)</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="240"/>
        <source>Show</source>
        <translation>Programa</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="242"/>
        <source>Show Videos</source>
        <translation>Mostrar vídeos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="243"/>
        <source>Show log with archive activities</source>
        <translation>Mostrar el registro de las actividades de archivado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="244"/>
        <source>Show the Archive Log Viewer</source>
        <translation>Mostrar el visor del registro de archivado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="245"/>
        <source>Size:</source>
        <translation>Tamaño:</translation>
    </message>
    <message numerus="yes">
        <location filename="themestrings.h" line="246"/>
        <source>Size: %n</source>
        <translation>
            <numerusform>Tamaño: %n</numerusform>
            <numerusform>Tamaño: %n</numerusform>
        </translation>
    </message>
    <message>
        <location filename="themestrings.h" line="249"/>
        <source>Start Time: %1</source>
        <translation>Hora de inicio: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="250"/>
        <source>Start to</source>
        <translation>Empezar a</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="251"/>
        <source>Start to Burn your archive to DVD</source>
        <translation>Empezar a grabar su archivo en DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="253"/>
        <source>Subtitle: %1</source>
        <translation>Subtítulo: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="254"/>
        <source>Test</source>
        <translation>Probar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="255"/>
        <source>Test created</source>
        <translation>Probar lo creado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="256"/>
        <source>Test created DVD</source>
        <translation>Probar el DVD creado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="257"/>
        <source>Theme description</source>
        <translation>Descripción del tema</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="258"/>
        <source>Theme for the DVD menu:</source>
        <translation>Tema para el menú del DVD:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="259"/>
        <source>Theme preview:</source>
        <translation>Vista previa del tema:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="264"/>
        <source>Title: %1</source>
        <translation>Título: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="265"/>
        <source>Tools and Utilities for archives</source>
        <translation>Herramientas y utilidades para los archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="268"/>
        <source>Use archive</source>
        <translation>Usar archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="269"/>
        <source>Used: %1</source>
        <translation>Usado: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="270"/>
        <source>Utilities</source>
        <translation>Utilidades</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="271"/>
        <source>Utilities for MythArchive</source>
        <translation>Utilidades para MythArchive</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="272"/>
        <source>Video Category</source>
        <translation>Categoría de Videos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="274"/>
        <source>Video category:</source>
        <translation>Categoría de vídeo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="275"/>
        <source>Videos</source>
        <translation>Vídeos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="276"/>
        <source>View progress of your archive or image</source>
        <translation>Ver el progreso de su archivo o imagen</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="277"/>
        <source>Write video to data dvd or file</source>
        <translation>Escribir vídeo en un DVD de datos o un archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="278"/>
        <source>XML File to Import</source>
        <translation>Archivo XML para importar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="279"/>
        <source>decrease seek amount</source>
        <translation>reducir la longitud del salto</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="281"/>
        <source>frame</source>
        <translation>fotograma</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="282"/>
        <source>increase seek amount</source>
        <translation>aumentar la longitud del salto</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="283"/>
        <source>move left</source>
        <translation>mover a la izquierda</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="284"/>
        <source>move right</source>
        <translation>mover a la derecha</translation>
    </message>
    <message numerus="yes">
        <location filename="themestrings.h" line="285"/>
        <source>profile: %n</source>
        <translation>
            <numerusform>perfil: %n</numerusform>
            <numerusform>perfil: %n</numerusform>
        </translation>
    </message>
    <message>
        <location filename="themestrings.h" line="287"/>
        <source>title goes here</source>
        <translation>el título va aquí</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="288"/>
        <source>to</source>
        <translation>para</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="290"/>
        <source>x.xx Gb</source>
        <translation>x.xx Gb</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="293"/>
        <source>~</source>
        <translation>~</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="187"/>
        <source>PL:</source>
        <translation>LR:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="15"/>
        <source>1</source>
        <translation>1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="176"/>
        <source>No videos available</source>
        <translation>No hay videos disponibles</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="154"/>
        <source>Log Viewer</source>
        <translation>Visor del Registro</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="64"/>
        <source>Change Encoding Profile</source>
        <translation>Cambiar Perfil de Codificación</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="17"/>
        <source>12.34GB</source>
        <translation>12.34GB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="95"/>
        <source>DVD Menu Theme</source>
        <translation>Tema del Menú del DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="229"/>
        <source>Select a theme</source>
        <translation>Seleccionar un tema</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="145"/>
        <source>Intro</source>
        <translation>Introducción</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="73"/>
        <source>Chapter Menu</source>
        <translation>Menú de Capítulos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="102"/>
        <source>Details</source>
        <translation>Detalles</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="218"/>
        <source>Select Archive Items</source>
        <translation>Seleccionar Archivos</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="175"/>
        <source>No files are selected for archive</source>
        <translation>No se han seleccionado ficheros para archivar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="292"/>
        <source>xxxxx mb</source>
        <translation>xxxxx mb</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="11"/>
        <source>0 mb</source>
        <translation>0 mb</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="263"/>
        <source>Title:</source>
        <translation>Título:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="252"/>
        <source>Subtitle:</source>
        <translation>Subtítulo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="247"/>
        <source>Start Date:</source>
        <translation>Fecha de Inicio:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="262"/>
        <source>Time:</source>
        <translation>Hora:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="97"/>
        <source>Description:</source>
        <translation>Descripción:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="261"/>
        <source>Thumb Image Selector</source>
        <translation>Selector de Miniaturas</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="86"/>
        <source>Current Position</source>
        <translation>Posición Actual</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="14"/>
        <source>0:00:00.00</source>
        <translation>0:00:00.00</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="215"/>
        <source>Seek Amount</source>
        <translation>Velocidad de Búsqueda</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="137"/>
        <source>Frame</source>
        <translation>Fotograma</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="286"/>
        <source>sep 13, 2004 11:00 pm (1h 15m)</source>
        <translation>sep 13, 2004 11:00 pm (1h 15m)</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="124"/>
        <source>File Finder To Import</source>
        <translation>Buscar Archivo a Importar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="248"/>
        <source>Start Time:</source>
        <translation>Hora de Inicio:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="219"/>
        <source>Select Associated Channel</source>
        <translation>Seleccionar Canal Asociado</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="60"/>
        <source>Chan. ID:</source>
        <translation>ID de Canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="62"/>
        <source>Chan. No:</source>
        <translation>Nº de Canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="56"/>
        <source>Callsign:</source>
        <translation>ID de emisora:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="167"/>
        <source>Name:</source>
        <translation>Nombre:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="151"/>
        <source>Local Channel</source>
        <translation>Canal Local</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="21"/>
        <source>A high quality profile giving approx. 1 hour of video on a single layer DVD</source>
        <translation>Perfil de alta calidad que proporciona aprox. 1 hora de video en un DVD monocapa</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="23"/>
        <source>A standard play profile giving approx. 2 hour of video on a single layer DVD</source>
        <translation>Perfil de calidad estándar que proporciona aprox. 2 horas de video en un DVD monocapa</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="22"/>
        <source>A long play profile giving approx. 4 hour of video on a single layer DVD</source>
        <translation>Perfil de larga duración que proporciona aprox. 4 horas de video en un DVD monocapa</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="20"/>
        <source>A extended play profile giving approx. 6 hour of video on a single layer DVD</source>
        <translation>Perfil de reproducción extendida que proporciona aprox. 6 horas de video en un DVD monocapa</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="25"/>
        <source>Add Recording</source>
        <translation>Añadir Grabación</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="27"/>
        <source>Add Video</source>
        <translation>Añadir Video</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="24"/>
        <source>Add File</source>
        <translation>Añadir Archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="58"/>
        <source>Cancel</source>
        <translation>Cancelar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="48"/>
        <source>Back</source>
        <translation>Atrás</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="133"/>
        <source>Finish</source>
        <translation>Terminar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="131"/>
        <source>Find</source>
        <translation>Buscar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="197"/>
        <source>Prev</source>
        <translation>Anterior</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="173"/>
        <source>Next</source>
        <translation>Siguiente</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="180"/>
        <source>OK</source>
        <translation>OK</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="139"/>
        <source>Home</source>
        <translation>Inicio</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="267"/>
        <source>Update</source>
        <translation>Actualizar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="117"/>
        <source>Exit</source>
        <translation>Salir</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="205"/>
        <source>Save</source>
        <translation>Guardar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="31"/>
        <source>Add video</source>
        <translation>Añadir vídeo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="211"/>
        <source>Search Channel</source>
        <translation>Buscar canal</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="208"/>
        <source>Search Callsign</source>
        <translation>Buscar ID de emisora</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="213"/>
        <source>Search Name</source>
        <translation>Buscar nombre</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="5"/>
        <source>%DATE%, %TIME%</source>
        <translation>%DATE%, %TIME%</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="78"/>
        <source>Choose where you would like your files archived.</source>
        <translation>Elija dónde desea archivar sus ficheros.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="185"/>
        <source>Output Type:</source>
        <translation>Tipo de salida:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="100"/>
        <source>Destination:</source>
        <translation>Destino:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="79"/>
        <source>Click here to find an output location...</source>
        <translation>Pulse aquí para buscar un lugar para la salida...</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="115"/>
        <source>Erase DVD-RW before burning</source>
        <translation>Borrar DVD-RW antes de grabar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="199"/>
        <source>Previous</source>
        <translation>Anterior</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="130"/>
        <source>Filter:</source>
        <translation>Filtro:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="231"/>
        <source>Select the file you wish to use.</source>
        <translation>Seleccione el archivo que desea usar.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="214"/>
        <source>See logs from your archive runs.</source>
        <translation>Ver los registros de las ejecuciones de sus archivos.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="16"/>
        <source>12.34 GB</source>
        <translation>12,34 GB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="77"/>
        <source>Choose the appearance of your DVD.</source>
        <translation>Elija el aspecto de su DVD.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="260"/>
        <source>Theme:</source>
        <translation>Tema:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="232"/>
        <source>Select the recordings and videos you wish to save.</source>
        <translation>Seleccione las grabaciones y vídeos que desea guardar.</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="266"/>
        <source>Up Level</source>
        <translation>Nivel superior</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="12"/>
        <source>0.00 GB</source>
        <translation>0,00 GB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="129"/>
        <source>Filesize: %1</source>
        <translation>Tamaño de archivo: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="202"/>
        <source>Recorded Time: %1</source>
        <translation>Tiempo grabado: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="7"/>
        <source>%&quot;|SUBTITLE|&quot; %%(|ORIGINALAIRDATE|) %%(|STARS|) %%DESCRIPTION%</source>
        <translation>%&quot;|SUBTITLE|&quot; %%(|ORIGINALAIRDATE|) %%(|STARS|) %%DESCRIPTION%</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="181"/>
        <source>Ok</source>
        <translation>Ok</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="190"/>
        <source>Parental Level: %1</source>
        <translation>Nivel parental: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="200"/>
        <source>Profile:</source>
        <translation>Perfil:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="182"/>
        <source>Old Size:</source>
        <translation>Tamaño anterior:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="170"/>
        <source>New Size:</source>
        <translation>Tamaño actual:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="273"/>
        <source>Video Category:</source>
        <translation>Categoría de vídeo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="291"/>
        <source>xxxxx MB</source>
        <translation>xxxxx MB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="10"/>
        <source>0 MB</source>
        <translation>0 MB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="289"/>
        <source>x.xx GB</source>
        <translation>x,xx GB</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="222"/>
        <source>Select Destination:</source>
        <translation>Seleccionar destino:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="192"/>
        <source>Parental level: %1</source>
        <translation>Nivel parental: %1</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="183"/>
        <source>Old size:</source>
        <translation>Tamaño anterior:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="171"/>
        <source>New size:</source>
        <translation>Tamaño nuevo:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="230"/>
        <source>Select a theme:</source>
        <translation>Seleccione un tema:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="164"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="72"/>
        <source>Chapter</source>
        <translation>Capítulo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="101"/>
        <source>Detail</source>
        <translation>Detalles</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="223"/>
        <source>Select File to Import</source>
        <translation>Seleccionar archivo a importar</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="66"/>
        <source>Channel ID:</source>
        <translation>ID de canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="70"/>
        <source>Channel Number:</source>
        <translation>Número de canal:</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="81"/>
        <source>Create DVD</source>
        <translation>Crear DVD</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="80"/>
        <source>Create Archive</source>
        <translation>Crear Archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="109"/>
        <source>Encode Video File</source>
        <translation>Codificar Archivo de Video</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="141"/>
        <source>Import Archive</source>
        <translation>Importar Archivo</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="44"/>
        <source>Archive Utilities</source>
        <translation>Utilidades de Archivo</translation>
    </message>
    <message>
        <source>Show Log Viewer</source>
        <translation type="vanished">Mostrar Visor del Registro</translation>
    </message>
    <message>
        <location filename="themestrings.h" line="193"/>
        <source>Play Created DVD</source>
        <translation>Reproducir el DVD Creado</translation>
    </message>
    <message>
        <source>Burn DVD</source>
        <translation type="vanished">Grabar DVD</translation>
    </message>
</context>
<context>
    <name>ThumbFinder</name>
    <message>
        <source>Save</source>
        <translation type="vanished">Guardar</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <location filename="../mytharchive/thumbfinder.cpp" line="870"/>
        <source>Exit, Save Thumbnails</source>
        <translation>Salir, Grabar Miniaturas</translation>
    </message>
    <message>
        <location filename="../mytharchive/thumbfinder.cpp" line="871"/>
        <source>Exit, Don&apos;t Save Thumbnails</source>
        <translation>Salir, No Grabar Miniaturas</translation>
    </message>
    <message>
        <location filename="../mytharchive/thumbfinder.cpp" line="863"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
</context>
<context>
    <name>VideoSelector</name>
    <message>
        <location filename="../mytharchive/videoselector.cpp" line="151"/>
        <source>Clear All</source>
        <translation>Desmarcar Todos</translation>
    </message>
    <message>
        <location filename="../mytharchive/videoselector.cpp" line="152"/>
        <source>Select All</source>
        <translation>Seleccionar Todos</translation>
    </message>
    <message>
        <location filename="../mytharchive/videoselector.cpp" line="555"/>
        <source>You need to enter a valid password for this parental level</source>
        <translation>Debe introducir una contraseña válida para este nivel parental</translation>
    </message>
    <message>
        <source>Cancel</source>
        <translation type="vanished">Cancelar</translation>
    </message>
    <message>
        <source>OK</source>
        <translation type="vanished">OK</translation>
    </message>
    <message>
        <location filename="../mytharchive/videoselector.cpp" line="334"/>
        <location filename="../mytharchive/videoselector.cpp" line="502"/>
        <source>All Videos</source>
        <translation>Todos los Videos</translation>
    </message>
    <message>
        <source>Parental Pin:</source>
        <translation type="vanished">PIN Parental:</translation>
    </message>
    <message>
        <location filename="../mytharchive/videoselector.cpp" line="144"/>
        <source>Menu</source>
        <translation>Menú</translation>
    </message>
</context>
</TS>
