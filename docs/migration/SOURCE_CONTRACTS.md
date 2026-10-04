# Снимок контрактов React 0.2.9

Точные исходные определения для переноса схем, значений по умолчанию, портов, горячих клавиш и нормализации. Это исходный код, а не уже реализованные C++ контракты. При конфликте helper и JSX проследить достижимый путь и добавить регрессионный сценарий. Не копировать React runtime в native.

## types.ts

```typescript
import React from 'react';

declare global {
    interface Window {
        aistudio?: any;
        electronAPI?: {
            setDownloadPath: (path: string) => void;
            getDownloadPath?: () => Promise<string>;
            selectFolder?: () => Promise<string | null>;
            selectDownloadFolder?: () => Promise<string | null>;
            onDownloadComplete: (callback: (event: any, data: { state: string, path: string }) => void) => () => void;
            showItemInFolder: (path: string) => void;
            onCloseRequested: (callback: () => void) => () => void;
            forceClose: () => void;
            moveBy?: (deltaX: number, deltaY: number) => void;
            minimize?: () => void;
            maximize?: () => void;
            close?: () => void;
            bringToFront?: () => void;
            focus?: () => void;
            isMaximized?: () => Promise<boolean>;
            onMaximizedChange?: (callback: (isMax: boolean) => void) => () => void;
            isAlwaysOnTop?: () => Promise<boolean>;
            toggleAlwaysOnTop?: () => Promise<boolean>;
            setAlwaysOnTop?: (flag: boolean) => void;
            onAlwaysOnTopChange?: (callback: (isAlwaysOnTop: boolean) => void) => () => void;
            syncBatchStatus?: (status: any) => void;
            minimizeToTray?: () => void;
            showWindow?: () => void;
            getTraySettings?: () => Promise<{ minimizeToTrayOnClose: boolean; minimizeToTrayOnMinimize: boolean }>;
            setTraySettings?: (settings: { minimizeToTrayOnClose?: boolean; minimizeToTrayOnMinimize?: boolean }) => Promise<{ success: boolean; settings: { minimizeToTrayOnClose: boolean; minimizeToTrayOnMinimize: boolean } }>;
            onTraySettingsUpdated?: (callback: (settings: { minimizeToTrayOnClose: boolean; minimizeToTrayOnMinimize: boolean }) => void) => () => void;
            onTrayAction?: (callback: (data: { action: string }) => void) => () => void;
            saveSession?: (sessionData: any) => Promise<any>;
            loadSession?: () => Promise<any>;
            openAutosaveFolder?: () => Promise<any>;
            listSessionBackups?: () => Promise<any[]>;
            restoreSessionBackup?: (backupPath: string) => Promise<any>;
            readSessionBackup?: (backupPath: string) => Promise<any>;
            clearSessionBackups?: () => Promise<any>;
            openNodeMiniApp?: (options: any) => Promise<boolean>;
            closeNodeMiniApp?: (nodeId: string) => Promise<boolean>;
            onMiniAppClosed?: (callback: (data: any) => void) => () => void;
            syncNodeAction?: (payload: any) => void;
            onNodeSyncAction?: (callback: (payload: any) => void) => () => void;
        };
    }
}

export type Resolution = '720p' | '1080p' | '1K' | '2K' | '4K';
export type CanvasColorMode = 'static' | 'dynamic';
export type InputColorMode = 'static' | 'dynamic';
export type Theme = 
  | 'cyan' 
  | 'azure'
  | 'amber'
  | 'teal'
  | 'rose'
  | 'purple' 
  | 'pink' 
  | 'red' 
  | 'orange' 
  | 'lime' 
  | 'emerald'
  | 'gray' 
  | 'pastel_mint'
  | 'pastel_lavender'
  | 'pastel_peach'
  | 'pastel_rose'
  | 'pastel_sky'
  | 'pastel_vanilla'
  | 'pastel_sage'
  | 'pastel_sand';
export type PanelStyle = 'classic' | 'modern';
export type PanelAnimation = 
  | 'shimmer' 
  | 'pulse' 
  | 'breath' 
  | 'wave' 
  | 'aurora' 
  | 'neon' 
  | 'shapes_bubbles'
  | 'shapes_ocean'
  | 'shapes_geometry'
  | 'shapes_techno'
  | 'shapes_cyber'
  | 'shapes_nature'
  | 'shapes_space'
  | 'none';
export type CursorSkin = 
  | 'prompt_modifier' 
  | 'default' 
  | 'cyber_neon' 
  | 'amber_gold' 
  | 'plasma_purple' 
  | 'modern_flat' 
  | 'modern_flat_dark' 
  | 'modern_flat_dark_cyan' 
  | 'modern_flat_dark_white'
  | 'sleek_black_white'
  | 'sleek_black_adaptive'
  | 'sleek_black_cyan'
  | 'sleek_black_amber'
  | 'sleek_black_emerald'
  | 'sleek_black_purple'
  | 'sleek_black_rose'
  | 'rounded_gradient_cyan'
  | 'rounded_gradient_adaptive'
  | 'rounded_gradient_purple'
  | 'rounded_gradient_violet_orange'
  | 'rounded_gradient_sunset'
  | 'rounded_gradient_emerald'
  | 'rounded_gradient_rose'
  | 'toy_adaptive'
  | 'toy_classic_blue'
  | 'toy_bubblegum'
  | 'toy_mint'
  | 'toy_amber'
  | 'toy_lilac';


export type ConnectionAnimationStyle = 
  | 'cyber_tron' 
  | 'neon_flow' 
  | 'pulse' 
  | 'shimmer' 
  | 'particle_stream' 
  | 'energy_beam' 
  | 'classic';

export type ConnectionColorMode = 
  | 'handle_type' 
  | 'theme' 
  | 'cyber_cyan' 
  | 'neon_amber' 
  | 'plasma_pink' 
  | 'matrix_green' 
  | 'rainbow';

export interface ConnectionAnimationConfig {
  style: ConnectionAnimationStyle;
  speed: number;          // 0.25 to 4.0 (multiplier, default 1.0)
  frequency: number;      // 1 to 8 (particle / pulse density, default 2)
  trailLength: number;    // 15 to 250 (px trail length, default 70)
  particleSize: number;   // 2 to 10 (head dot / photon size in px, default 4)
  glowIntensity: number;  // 0.1 to 1.0 (glow bloom strength, default 0.8)
  flowDirection: 'forward' | 'reverse'; // default 'forward'
  colorMode: ConnectionColorMode; // default 'handle_type'
}

export const DEFAULT_CONNECTION_ANIMATION_CONFIG: ConnectionAnimationConfig = {
  style: 'cyber_tron',
  speed: 1.0,
  frequency: 2,
  trailLength: 70,
  particleSize: 4.5,
  glowIntensity: 0.8,
  flowDirection: 'forward',
  colorMode: 'handle_type',
};

export enum NodeType {
  TEXT_INPUT = 'TEXT_INPUT',
  IMAGE_INPUT = 'IMAGE_INPUT',
  PROMPT_PROCESSOR = 'PROMPT_PROCESSOR',
  VIDEO_PROMPT_PROCESSOR = 'VIDEO_PROMPT_PROCESSOR',
  IMAGE_OUTPUT = 'IMAGE_OUTPUT',
  VIDEO_OUTPUT = 'VIDEO_OUTPUT',
  PROMPT_ANALYZER = 'PROMPT_ANALYZER',
  CHARACTER_ANALYZER = 'CHARACTER_ANALYZER',
  CHARACTER_GENERATOR = 'CHARACTER_GENERATOR',
  CHARACTER_CARD = 'CHARACTER_CARD',
  IMAGE_ANALYZER = 'IMAGE_ANALYZER',
  IMAGE_EDITOR = 'IMAGE_EDITOR',
  IMAGE_SEQUENCE_GENERATOR = 'IMAGE_SEQUENCE_GENERATOR',
  PROMPT_SEQUENCE_EDITOR = 'PROMPT_SEQUENCE_EDITOR',
  GEMINI_CHAT = 'GEMINI_CHAT',
  TRANSLATOR = 'TRANSLATOR',
  SCRIPT_GENERATOR = 'SCRIPT_GENERATOR',
  SCRIPT_VIEWER = 'SCRIPT_VIEWER',
  NOTE = 'NOTE',
  REROUTE_DOT = 'REROUTE_DOT',
  PROMPT_SANITIZER = 'PROMPT_SANITIZER',
  DATA_READER = 'DATA_READER',
  VIDEO_EDITOR = 'VIDEO_EDITOR',
  MEDIA_VIEWER = 'MEDIA_VIEWER',
  DATA_PROTECTION = 'DATA_PROTECTION',
  POSE_CREATOR = 'POSE_CREATOR',
  THREE_D_GENERATOR = 'THREE_D_GENERATOR',
}

export type LogLevel = 'info' | 'warning' | 'error' | 'success';

export interface LogEntry {
    id: string;
    timestamp: number;
    level: LogLevel;
    message: string;
    details?: any;
}

export type TutorialStep = 
  | 'idle'
  | 'text_input_0' 
  | 'text_input_1' 
  | 'text_input_2' 
  | 'prompt_processor_enhance' 
  | 'prompt_processor_waiting'
  | 'image_output_generate'
  | 'image_output_generating'
  | 'toolbar_group_catalog'
  | 'toolbar_group_general'
  | 'toolbar_group_input'
  | 'toolbar_group_processing'
  | 'toolbar_group_character'
  | 'toolbar_group_output'
  | 'toolbar_group_ai'
  | 'toolbar_group_scripts'
  | 'toolbar_group_video'
  | 'toolbar_group_file'
  | 'tutorial_success_message'
  | 'completed';

export interface TutorialState {
  isActive: boolean;
  step: TutorialStep;
  currentTargetId: string | null;
}

export type Tool = 'edit' | 'cutter' | 'selection' | 'reroute' | 'zoom';
export type LineStyle = 'spaghetti' | 'orthogonal';
export type Alignment = 'left' | 'center-x' | 'right' | 'top' | 'center-y' | 'bottom' | 'distribute-horizontal' | 'distribute-vertical';
export type DockMode = 'full' | 'left' | 'right' | 'tl' | 'tr' | 'bl' | 'br' | 'q1' | 'q2' | 'q3' | 'q4';
export type ToolbarViewMode = 'full' | 'simple' | 'analysis' | 'video' | 'characters' | '3d';

export interface Point {
  x: number;
  y: number;
}

export interface SmartGuide {
  type: 'horizontal' | 'vertical';
  position: number;
  start: number;
  end: number;
}

export interface CharacterConcept {
  id: string; // e.g., 'character-1'
  name?: string;
  prompt: string;
  image: string | null; // base64 data URL
  fullDescription?: string;
}

export interface DockState {
    mode: DockMode;
    original: {
        x: number;
        y: number;
        width: number;
        height: number;
    };
}

export interface Node {
  id: string;
  type: NodeType;
  position: Point;
  title: string;
  value: string; // For text inputs, processed prompt, image URL, or JSON for analyzer
  width: number;
  height: number;
  isCollapsed?: boolean;
  isNewlyCreated?: boolean;
  isPinned?: boolean; // New property
  isDetachedWindow?: boolean; // Detached into mini-app Electron window
  collapsedHandles?: boolean; // New property to toggle visibility of detailed output handles
  aspectRatio?: string;
  model?: string;
  autoDownload?: boolean;
  autoSaveImages?: boolean;
  resolution?: Resolution;
  dockState?: DockState;
  customPrompt?: string; // New property for custom prompts within nodes without inputs
  quality?: string;
  outputFormat?: string;
  size?: string;
  duration?: string; // Video duration: e.g. '5s', '10s'
  useBatch?: boolean; // Batch API mode toggle
  videoMode?: 'text_to_video' | 'image_to_video' | 'video_edit'; // Omni Flash video generation mode
}

export interface Connection {
  id: string;
  fromNodeId: string;
  toNodeId: string;
  fromHandleId?: string;
  toHandleId?: string;
}

export interface Group {
  id: string;
  title: string;
  position: Point;
  width: number;
  height: number;
  nodeIds: string[];
}

export interface ConnectingInfo {
  fromNodeId: string;
  fromPoint: Point;
  fromHandleId?: string;
  fromType: 'text' | 'image' | 'character_data' | 'video' | 'audio' | null;
  isReconnecting?: boolean;
  originalToNodeId?: string;
  originalToHandleId?: string;
}

export interface DraggingInfo {
  type: 'node' | 'group';
  id: string;
  offsets: Map<string, Point>; // Map of nodeId -> offset
  initialPositions?: Map<string, Point>; // Track initial positions for snap-back logic
  isDetaching?: boolean;
}

// New types for the Prompt Library
export enum LibraryItemType {
  FOLDER = 'FOLDER',
  PROMPT = 'PROMPT',
}

export interface LibraryItem {
  id: string;
  type: LibraryItemType;
  name: string;
  parentId: string | null;
  content?: string; // Only for prompts
  driveFileId?: string;
}

// Duplicated from useCatalog.ts to be accessible globally
export enum ContentCatalogItemType {
    FOLDER = 'FOLDER',
    ITEM = 'ITEM',
}
export interface ContentCatalogItem {
    id: string;
    type: ContentCatalogItemType;
    name: string;
    parentId: string | null;
    content?: any;
    driveFileId?: string;
}

// New types for the Tab System
export interface CanvasState {
  nodes: Node[];
  connections: Connection[];
  groups: Group[];
  viewTransform: { scale: number; translate: Point };
  nodeIdCounter: number;
  fullSizeImageCache?: { [nodeId: string]: { [frameNumber: number]: string } };
}

export interface Tab {
  id: string;
  name: string;
  state: CanvasState;
}

// Toast types
export type ToastType = 'success' | 'info' | 'error' | 'warning';
export interface Toast {
    id: number;
    message: string;
    type: ToastType;
    action?: {
        label: string;
        onClick: () => void;
    };
}

// Global Task Queue System
export type TaskStatus = 'queued' | 'running' | 'completed' | 'failed' | 'cancelled';

export type BatchJobState = 'PENDING' | 'RUNNING' | 'SUCCEEDED' | 'FAILED' | 'CANCELLED' | 'EXPIRED' | 'UNSPECIFIED';

export interface BatchJobItem {
    id: string; // internal frame id or identifier
    frameIndex?: number;
    prompt: string;
    aspectRatio?: string;
    resolution?: string;
    quality?: string;
    outputFormat?: string;
    size?: string;
    images?: { base64ImageData: string; mimeType: string }[];
    autoCrop169?: boolean;
    autoDownload?: boolean;
    autoSaveImages?: boolean;
    status: TaskStatus;
    resultUrl?: string;
    error?: string;
}

export interface BatchJobRecord {
    id: string; // client uuid e.g. "batch-174..."
    name: string; // Gemini resource name, e.g. "batches/..."
    displayName?: string;
    model: string;
    createdAt: number;
    updatedAt?: number;
    completedAt?: number;
    state: BatchJobState;
    nodeId: string;
    nodeTitle?: string;
    tabId?: string;
    tabName?: string;
    isSequence: boolean;
    deviceId?: string;
    items: BatchJobItem[];
    rawJsonl?: string;
    error?: string;
}

export interface GenerationTask {
    id: string;
    nodeId: string;
    nodeTitle?: string;
    frameIndex?: number;
    prompt: string;
    type: 'image_edit' | 'image_gen' | 'sequence_frame' | 'character_gen' | 'video_gen';
    status: TaskStatus;
    createdAt: number;
    startedAt?: number;
    completedAt?: number;
    error?: string;
    resultUrl?: string;
    thumbnailUrl?: string;
    tabId?: string;
    tabName?: string;
    abortController?: AbortController;
    execute?: (signal: AbortSignal) => Promise<string>;
    onSuccess?: (resultUrl: string) => void | Promise<void>;
    onError?: (error: any) => void;
    isBatch?: boolean;
    batchJobName?: string;
    batchJobId?: string;
    itemCount?: number;
}

// Global Operation Tracking
export interface ActiveOperation {
    id: string; // usually nodeId
    type: 'generation' | 'chain' | 'analysis' | 'video' | 'sequence';
    description: string;
    tabId: string;
    tabName: string;
}

// --- NEW: Global Media Player State ---
export interface GlobalMediaState {
    nodeId: string;
    name: string;
    isPlaying: boolean;
    currentTime: number;
    duration: number;
    volume: number;
    type: 'audio' | 'video';
    command?: 'play' | 'pause' | 'stop' | 'seek'; // Command signal from global UI to Node
    commandTimestamp?: number; // To differentiate commands
    seekTarget?: number; // Used when command is 'seek'
}

// A subset of NodeViewProps that all content components will receive
export interface NodeContentProps {
  node: Node;
  isSelected?: boolean; // Added isSelected prop
  onValueChange: (nodeId: string, value: string) => void;
  onRenameNode: (nodeId: string, currentTitle: string) => void;
  onEnhance: (nodeId: string) => void;
  isEnhancing: boolean;
  onEnhanceVideo: (nodeId: string) => void;
  isEnhancingVideo: boolean;
  onSanitize: (nodeId: string) => void;
  isSanitizing: boolean;
  onAnalyze: (nodeId: string) => void;
  isAnalyzing: boolean;
  onAnalyzeCharacter: (nodeId: string) => void;
  isAnalyzingCharacter: boolean;
  onAnalyzeImage: (nodeId: string) => void;
  onImageToText?: (nodeId: string) => void; // New prop for OCR
  isAnalyzingImage: boolean;
  onGenerateImage: (nodeId: string, cardIndex?: number) => void;
  isGeneratingImage: boolean;
  onExecuteChain: (nodeId: string) => void;
  isExecutingChain: boolean;
  onStopChainExecution: () => void;
  onEditImage: (nodeId: string, indices?: number[]) => void;
  onStopEdit?: (nodeId?: string) => void;
  isEditingImage: boolean;
  onCopyNodeValue: (nodeId: string) => void;
  onDuplicateNodeWithContent: (nodeId: string) => void;
  onPasteImage: (nodeId: string, imageFile?: File | null) => Promise<void>;
  onDownloadImage: (nodeId: string) => void;
  onAspectRatioChange: (nodeId: string, aspectRatio: string) => void;
  onModelChange: (nodeId: string, model: string) => void;
  onQualityChange?: (nodeId: string, quality: string) => void;
  onOutputFormatChange?: (nodeId: string, outputFormat: string) => void;
  onSizeChange?: (nodeId: string, size: string) => void;
  onAutoDownloadChange: (nodeId: string, enabled: boolean) => void;
  onCustomPromptChange?: (nodeId: string, prompt: string) => void;
  onSendMessage: (nodeId: string) => void;
  isChatting: boolean;
  onTranslate: (nodeId: string) => void;
  isTranslating: boolean;
  onRefreshImageEditor: (nodeId: string) => void;
  onRefreshChat: (nodeId: string) => void;
  connectedInputs?: Set<string | undefined>;
  onSetImageEditorOutputToInput: (nodeId: string) => void;
  onSetPoseOutputToImage?: (nodeId: string, dataUrl: string) => void;
  onProcessImage: (nodeId: string) => void;
  isProcessingImage: boolean;
  connectedImageSources?: (string | null)[];
  connectedCharacterData?: any[];
  libraryItems: LibraryItem[];
  t: (key: string, options?: { [key: string]: string | number }) => string;
  deselectAllNodes: () => void;
  onSelectNode: () => void; // New prop for selecting the node
  onProcessChainForward: (nodeId: string) => void;
  onGenerateScript: (nodeId: string) => void;
  isGeneratingScript: boolean;
  onLoadScriptFile: (nodeId: string) => void;
  onSaveScriptToDisk: (nodeId: string) => void;
  onSaveMediaToDisk?: (nodeId: string) => void; // Added
  onGenerateCharacters: (nodeId: string) => void;
  isGeneratingCharacters: boolean; 
  onGenerateVideo: (nodeId: string) => void;
  onStopVideo?: (nodeId?: string) => void;
  isGeneratingVideo: boolean;
  onDurationChange?: (nodeId: string, duration: string) => void;
  onUseBatchChange?: (nodeId: string, useBatch: boolean) => void;
  onVideoModeChange?: (nodeId: string, videoMode: 'text_to_video' | 'image_to_video' | 'video_edit') => void;
  onResolutionChange: (nodeId: string, resolution: '720p' | '1080p' | '1K' | '2K' | '4K') => void;
  onLoadImageSequenceFile: (nodeId: string) => void;
  onLoadPromptSequenceFile: (nodeId: string) => void;
  onGenerateImageSequence: (nodeId: string, startIndex?: number) => void;
  onGenerateSelectedFrames: (nodeId: string) => void;
  onStopImageSequence: () => void;
  isGeneratingSequence: boolean;
  onRegenerateFrame: (nodeId: string, frameNumber: number, suppliedParsedValue?: any) => void;
  onDownloadImageFromUrl: (imageUrl: string, frameNumber: number, prompt: string, filenameOverride?: string) => void;
  onCopyImageToClipboard: (imageUrl: string) => Promise<void>;
  onSaveCharacterCard: (nodeId: string, cardIndex?: number) => void;
  onLoadCharacterCard: (nodeId: string) => void;
  onOutputHandleMouseDown: (e: React.MouseEvent<HTMLDivElement>, nodeId: string, handleId?: string) => void;
  onOutputHandleTouchStart: (e: React.TouchEvent<HTMLDivElement>, nodeId: string, handleId?: string) => void;
  getHandleColor: (type: 'text' | 'image' | 'character_data' | 'video' | 'audio' | null, handleId?: string) => string;
  handleCursor: string;
  onDetachAndPasteConcept?: (sequenceNodeId: string, conceptToPaste: any) => void;
  onDetachImageToNode: (imageDataUrl: string, sourceNodeId: string) => void;
  onSaveCharacterToCatalog: (nodeId: string, cardIndex?: number) => void;
  onSaveGeneratedCharacterToCatalog: (characterData: any) => void;
  onSaveScriptToCatalog: (nodeId: string) => void;
  onSaveSequenceToCatalog: (nodeId: string) => void;
  setError: (error: string | null) => void;
  setImageViewer: (viewerState: { sources: { src: string; frameNumber: number; prompt?: string; model?: string; aspectRatio?: string; resolution?: string; }[], initialIndex: number } | null) => void;
  addToast: (message: string, type?: ToastType, action?: { label: string, onClick: () => void }) => void;
  getFullSizeImage: (nodeId: string, frameNumber: number) => string | undefined;
  setFullSizeImage: (nodeId: string, frameNumber: number, dataUrl: string) => void;
  clearImagesForNodeFromCache: (nodeId: string) => void;
  onUpdateCharacterDescription?: (nodeId: string, cardIndex: number) => void; // Updated: added cardIndex
  isUpdatingDescription?: string | null; // NodeId-CardIndex
  onModifyCharacter?: (nodeId: string, cardIndex: number, instruction: string) => void; // New prop
  isModifyingCharacter?: string | null; // NodeId-CardIndex
  onTranslateScript: (nodeId: string) => void;
  isTranslatingScript: string | null;
  onReadData: (nodeId: string) => void;
  getUpstreamNodeValues: (nodeId: string, handleId?: string, currentNodes?: Node[], optimizedForUI?: boolean) => (string | { base64ImageData: string, mimeType: string })[];
  onRefreshUpstreamData: (nodeId: string, handleId?: string) => void;
  onModifyPromptSequence: (nodeId: string) => void;
  isModifyingPromptSequence: boolean;
  onDetachNodeFromGroup: (nodeId: string) => void;
  viewTransform?: { scale: number; translate: Point };
  isStoppingSequence: boolean;
  onSavePromptToLibrary: (content: string) => void;
  onSaveToLibrary: (content: string, folderName: string) => void;
  // New props for improved CharacterGeneratorNode
  isStopping: boolean;
  onStopGeneration: () => void;
  clearSelectionsSignal: number;
  onGenerateCharacterImage: (nodeId: string, characterId: string) => void;
  isGeneratingCharacterImage: string | null;
  onDetachCharacter: (characterData: any, generatorNode: Node) => void;
  // Global processing flag to block new actions
  isGlobalProcessing: boolean;
  // Additional Props required by certain nodes like ImageInputNode
  onAddNode?: (type: NodeType, position: Point, title?: string, options?: { centerNode?: boolean; alignToInput?: boolean }) => string;
  onDeleteNode?: (nodeId: string) => void;
  handleDockNode?: (nodeId: string, mode: DockMode) => void;
  handleUndockNode?: (nodeId: string) => void;
  handleDetachNodeToMiniApp?: (nodeId: string) => void;
  handleReattachNodeFromMiniApp?: (nodeId: string) => void;
  onCutConnections?: (nodeId: string) => void;
  onToggleNodePin?: (nodeId: string) => void; // New Handler
  
  // Tutorial State
  tutorialStep?: TutorialStep;
  advanceTutorial?: () => void;
  skipTutorial?: () => void;
}

// Sound Notifications
export type SoundNotificationType = 
    | 'batch_success' 
    | 'batch_error' 
    | 'autosave' 
    | 'task_success' 
    | 'task_error' 
    | 'info' 
    | 'click';

export type SoundTheme = 'modern' | 'crystal' | 'organic' | 'minimal';

export interface SoundNotificationSettings {
    soundEnabled: boolean;
    masterVolume: number; // 0.0 to 1.0
    soundTheme: SoundTheme;
    enableBatchSuccessSound: boolean;
    enableBatchErrorSound: boolean;
    enableAutosaveSound: boolean;
    enableTaskCompleteSound: boolean;
    enableGeneralNotificationSound: boolean;
    batchSuccessVolume: number; // 0.0 to 1.0
    batchErrorVolume: number; // 0.0 to 1.0
    autosaveVolume: number; // 0.0 to 1.0
    taskCompleteVolume: number; // 0.0 to 1.0
    notificationVolume: number; // 0.0 to 1.0
}
```

## localization.ts

```typescript

import { createContext, useContext, Dispatch, SetStateAction } from 'react';
import { en } from './locales/en';
import { ru } from './locales/ru';
import { es } from './locales/es';
import { uz } from './locales/uz';
import { fr } from './locales/fr';
import { de } from './locales/de';
import { it } from './locales/it';
import { pt } from './locales/pt';
import { zh } from './locales/zh';
import { ja } from './locales/ja';
import { ko } from './locales/ko';

export const languages = {
  en: { name: 'English', short: 'EN', nativeName: 'English' },
  ru: { name: 'Russian', short: 'RU', nativeName: 'Русский' },
  es: { name: 'Spanish', short: 'ES', nativeName: 'Español' },
  fr: { name: 'French', short: 'FR', nativeName: 'Français' },
  de: { name: 'German', short: 'DE', nativeName: 'Deutsch' },
  it: { name: 'Italian', short: 'IT', nativeName: 'Italiano' },
  pt: { name: 'Portuguese', short: 'PT', nativeName: 'Português' },
  uz: { name: 'Uzbek', short: 'UZ', nativeName: "O'zbek" },
  zh: { name: 'Chinese', short: 'ZH', nativeName: '中文' },
  ja: { name: 'Japanese', short: 'JA', nativeName: '日本語' },
  ko: { name: 'Korean', short: 'KO', nativeName: '한국어' },
};

export type LanguageCode = keyof typeof languages;

const translationData: Record<string, any> = {
  en,
  ru,
  es,
  uz,
  fr,
  de,
  it,
  pt,
  zh,
  ja,
  ko
  // Other languages fall back to EN for now as we don't have full translation files yet
};

export type TranslationKey = keyof typeof en;

export const getTranslation = (lang: LanguageCode, key: TranslationKey, options?: { [key: string]: string | number }) => {
  const langData = translationData[lang] || translationData['en'];
  const enData = translationData['en'];

  // Fallback to EN if key is missing in selected language
  let text = langData[key] || enData[key] || key;

  if (options) {
    Object.entries(options).forEach(([k, v]) => {
      text = text.replace(`{${k}}`, String(v));
    });
  }
  return text;
};

export interface LanguageContextType {
  // The language currently being displayed in the UI (either EN or Secondary)
  language: LanguageCode;
  setLanguage: Dispatch<SetStateAction<LanguageCode>>;

  // The user's preferred non-English language (e.g. RU or ES)
  secondaryLanguage: LanguageCode;
  setSecondaryLanguage: Dispatch<SetStateAction<LanguageCode>>;

  t: (key: TranslationKey | string, options?: { [key: string]: string | number }) => string;
}

export const LanguageContext = createContext<LanguageContextType | undefined>(undefined);

export const useLanguage = () => {
  const context = useContext(LanguageContext);
  if (!context) {
    throw new Error('useLanguage must be used within a LanguageProvider');
  }
  return context;
};
```

## utils/nodeUtils.ts

```typescript




import { Node, NodeType, Connection, Point } from '../types';

export const HEADER_HEIGHT = 40;
export const CONTENT_PADDING = 12;
export const COLLAPSED_NODE_HEIGHT = HEADER_HEIGHT + 4; 

export const RATIO_INDICES: Record<string, number> = {
    '1:1': 1,
    '16:9': 2,
    '9:16': 3
};

export const isRestrictedDockingNode = (type: NodeType): boolean => {
    return [
        NodeType.IMAGE_EDITOR,
        NodeType.PROMPT_SEQUENCE_EDITOR,
        NodeType.IMAGE_SEQUENCE_GENERATOR,
        NodeType.POSE_CREATOR,
        NodeType.THREE_D_GENERATOR
    ].includes(type);
};

// Math Helpers for Intersection Logic
const distanceToSegment = (p: Point, a: Point, b: Point) => {
    const pa = { x: p.x - a.x, y: p.y - a.y };
    const ba = { x: b.x - a.x, y: b.y - a.y };
    const h = Math.max(0, Math.min(1, (pa.x * ba.x + pa.y * ba.y) / (ba.x * ba.x + ba.y * ba.y)));
    const dx = pa.x - h * ba.x;
    const dy = pa.y - h * ba.y;
    return Math.sqrt(dx * dx + dy * dy);
};

const getCubicBezierPoint = (t: number, p0: Point, p1: Point, p2: Point, p3: Point): Point => {
    const k = 1 - t;
    return {
        x: k * k * k * p0.x + 3 * k * k * t * p1.x + 3 * k * t * t * p2.x + t * t * t * p3.x,
        y: k * k * k * p0.y + 3 * k * t * t * p1.y + 3 * k * t * t * p2.y + t * t * t * p3.y
    };
};

export const isPointNearConnection = (
    point: Point,
    start: Point,
    end: Point,
    threshold: number = 20
): boolean => {
    // Spaghetti Style (Bezier) Approximation
    const cp1 = { x: start.x + Math.abs(end.x - start.x) * 0.5, y: start.y };
    const cp2 = { x: end.x - Math.abs(end.x - start.x) * 0.5, y: end.y };
    
    // Sample points along the curve
    const steps = 10;
    for (let i = 0; i <= steps; i++) {
        const t = i / steps;
        const p = getCubicBezierPoint(t, start, cp1, cp2, end);
        const dist = Math.hypot(point.x - p.x, point.y - p.y);
        if (dist < threshold) return true;
    }
    
    // Fallback: Check direct distance for straight segments or near endpoints
    if (distanceToSegment(point, start, end) < threshold) return true;

    return false;
};

export const calculateGroupBounds = (nodesInGroup: Node[]) => {
    if (nodesInGroup.length === 0) return null;
    
    let minX = Infinity, minY = Infinity, maxX = -Infinity, maxY = -Infinity;
    nodesInGroup.forEach(node => {
        minX = Math.min(minX, node.position.x);
        minY = Math.min(minY, node.position.y);
        maxX = Math.max(maxX, node.position.x + node.width);
        
        const height = node.isCollapsed ? COLLAPSED_NODE_HEIGHT : node.height;
        maxY = Math.max(maxY, node.position.y + height);
    });

    const padding = 30;
    const paddingTop = 70;

    return {
        position: { x: minX - padding, y: minY - paddingTop },
        width: (maxX - minX) + (padding * 2),
        height: (maxY - minY) + paddingTop + padding
    };
};

export const getOutputHandleType = (node: Node, handleId?: string): 'text' | 'image' | 'character_data' | 'video' | 'audio' | null => {
    switch (node.type) {
        case NodeType.TEXT_INPUT: return 'text';
        case NodeType.IMAGE_INPUT:
            if (handleId === 'text') return 'text';
            return 'image';
        case NodeType.PROMPT_PROCESSOR: return 'text';
        case NodeType.PROMPT_SANITIZER: return 'text';
        case NodeType.VIDEO_PROMPT_PROCESSOR: return 'text';
        case NodeType.TRANSLATOR: return 'text';
        case NodeType.PROMPT_ANALYZER: return 'text';
        case NodeType.CHARACTER_ANALYZER: return 'text';
        case NodeType.CHARACTER_GENERATOR: return 'character_data';
        case NodeType.CHARACTER_CARD: 
            if (handleId === 'image') return 'image';
            if (['prompt', 'appearance', 'personality', 'clothing'].includes(handleId || '')) return 'text';
            if (handleId === 'all_data') return 'character_data';
            if (handleId === 'primary_data') return 'character_data';
            return 'character_data';
        case NodeType.IMAGE_ANALYZER:
            if (handleId === 'image') return 'image';
            if (handleId === 'text') return 'text';
            return null; // Disable default handle to use custom handles in component
        case NodeType.IMAGE_EDITOR: return 'image';
        case NodeType.GEMINI_CHAT: return null;
        case NodeType.IMAGE_OUTPUT: return 'image';
        case NodeType.VIDEO_OUTPUT: return 'video';
        case NodeType.SCRIPT_GENERATOR: return 'text';
        case NodeType.SCRIPT_VIEWER:
            if (handleId === 'all-image-prompts' || handleId === 'all-video-prompts' || handleId === 'full-json') return 'text';
            return 'text';
        case NodeType.PROMPT_SEQUENCE_EDITOR:
             if (handleId === 'all_data') return 'text';
             // Removed 'prompt_data' output
             return null;
        case NodeType.IMAGE_SEQUENCE_GENERATOR:
            if (handleId === 'all_images') return 'image';
            return null;
        case NodeType.NOTE: {
             if (handleId === 'all_images') return 'image';
             if (handleId === 'all_captions') return 'text';
             try {
                 const parsed = JSON.parse(node.value || '{}');
                 if (parsed.activeTab === 'reference') return null;
                 return 'text';
             } catch {
                 return 'text';
             }
        }
        case NodeType.REROUTE_DOT:
            try {
                const parsed = JSON.parse(node.value || '{}');
                return parsed.type || null;
            } catch {
                return null;
            }
        // Video Editor has no outputs for now
        case NodeType.VIDEO_EDITOR: return 'video';
        case NodeType.MEDIA_VIEWER: 
             try {
                const parsed = JSON.parse(node.value || '{}');
                return parsed.type === 'audio' ? 'audio' : 'video';
            } catch {
                return 'video';
            }
        case NodeType.DATA_PROTECTION: return 'text';
        case NodeType.POSE_CREATOR: return 'image';
        case NodeType.THREE_D_GENERATOR:
            if (handleId === 'image') return 'image';
            return 'text';
        default: return null;
    }
};

export const getInputHandleType = (node: Node, handleId?: string): 'text' | 'image' | 'character_data' | 'video' | 'audio' | null => {
    switch (node.type) {
        case NodeType.TEXT_INPUT: return null;
        case NodeType.IMAGE_INPUT:
            if (handleId === 'text') return 'text';
            return 'image';
        case NodeType.PROMPT_PROCESSOR: return 'text';
        case NodeType.PROMPT_SANITIZER: return 'text';
        case NodeType.VIDEO_PROMPT_PROCESSOR: return 'text';
        case NodeType.TRANSLATOR: return 'text';
        case NodeType.PROMPT_ANALYZER: return 'text';
        case NodeType.CHARACTER_ANALYZER: return 'text';
        case NodeType.CHARACTER_GENERATOR: return 'text';
        case NodeType.IMAGE_ANALYZER: return 'image';
        case NodeType.IMAGE_EDITOR: 
            if (handleId === 'image_b') return 'image';
            return handleId as 'text' | 'image';
        case NodeType.IMAGE_OUTPUT: return 'text';
        case NodeType.VIDEO_OUTPUT: return 'text';
        case NodeType.IMAGE_SEQUENCE_GENERATOR:
            if (handleId === 'prompt_input') return 'text';
            return 'character_data';
        case NodeType.GEMINI_CHAT: return 'text'; // Allow feeding text into Chat
        case NodeType.SCRIPT_GENERATOR: return 'text';
        case NodeType.SCRIPT_VIEWER: return null;
        case NodeType.PROMPT_SEQUENCE_EDITOR: 
            // Changed from reference_data to prompts_sequence and ensure it returns text
            if (handleId === 'prompts_sequence') return 'text';
            return null;
        case NodeType.DATA_READER: return null;
        case NodeType.REROUTE_DOT: return null;
        case NodeType.VIDEO_EDITOR: 
            // Specific handles for Video Editor
            if (handleId === 'video') return 'video';
            if (handleId === 'audio') return 'audio';
            if (handleId === 'image') return 'image';
            if (handleId === 'text') return 'text';
            return null; 
        case NodeType.NOTE:
            // Ensure this returns text to unblock connection
            if (handleId === 'prompt_data') return 'text';
            return null;
        case NodeType.MEDIA_VIEWER: return null;
        case NodeType.DATA_PROTECTION: return 'text';
        case NodeType.POSE_CREATOR: return null;
        case NodeType.CHARACTER_CARD: return 'text';
        case NodeType.THREE_D_GENERATOR:
            if (handleId === 'text') return 'text';
            return 'image';
        default: return null;
    }
};

export const getEmptyValueForNodeType = (node: Node): string => {
    const { type } = node;
    switch (type) {
        case NodeType.THREE_D_GENERATOR:
            return JSON.stringify({
                mode: 'multiview_to_3d',
                modelVersion: 'v2.5-20250123',
                texture: true,
                textureQuality: 'standard',
                textureAlignment: 'original_image',
                pbr: true,
                quadMesh: false,
                prompt: '',
                image: null,
                multiview: { front: null, left: null, back: null, right: null },
                status: 'idle',
                progress: 0,
                activeTab: 'preview3d'
            });
        case NodeType.POSE_CREATOR:
            return JSON.stringify({ 
                image: null, 
                aspectRatio: '1:1', 
                resolution: '1K', 
                joints: [] // Initialized on mount if empty
            });
        case NodeType.VIDEO_EDITOR:
            return JSON.stringify({ 
                currentTime: 0, 
                totalDuration: 30, 
                clips: [], 
                tracks: [{ id: 2, name: 'V2', type: 'video', isMuted: false, isVisible: true }, { id: 1, name: 'V1', type: 'video', isMuted: false, isVisible: true }, { id: 101, name: 'A1', type: 'audio', isMuted: false, isVisible: true }],
                mediaFiles: [],
                isPlaying: false, 
                zoom: 20
            });
        
        // Fallback for others
        case NodeType.TEXT_INPUT:
        case NodeType.PROMPT_SANITIZER:
        case NodeType.IMAGE_OUTPUT:
        case NodeType.VIDEO_OUTPUT:
            return '';
        case NodeType.NOTE: return JSON.stringify({ text: '', references: [], activeTab: 'note' });
        case NodeType.PROMPT_PROCESSOR: return JSON.stringify({ inputPrompt: '', prompt: '', safePrompt: true });
        case NodeType.VIDEO_PROMPT_PROCESSOR: return JSON.stringify({ inputPrompt: '', prompt: '' });
        case NodeType.IMAGE_INPUT: return JSON.stringify({ image: null, prompt: '' });
        case NodeType.PROMPT_ANALYZER: return JSON.stringify({ environment: '', characters: [], action: '', emotion: '', style: '', softPrompt: false });
        case NodeType.CHARACTER_ANALYZER: return JSON.stringify({ character: '', clothing: '' });
        case NodeType.CHARACTER_GENERATOR: return JSON.stringify({ prompt: '', characters: [] });
        case NodeType.CHARACTER_CARD: return JSON.stringify([{ name: 'New Entity 1', index: 'Entity-1', image: null, thumbnails: { '1:1': null, '16:9': null, '9:16': null }, selectedRatio: '1:1', prompt: '', fullDescription: '' }]);
        case NodeType.IMAGE_ANALYZER: return JSON.stringify({ image: null, description: '', softPrompt: false });
        case NodeType.IMAGE_SEQUENCE_GENERATOR: return JSON.stringify({ prompts: [], images: {}, currentIndex: -1, isGenerating: false, autoDownload: false, selectedFrameNumber: null, frameStatuses: {}, aspectRatio: '16:9', resolution: '1K', characterConcepts: [], model: 'gemini-2.5-flash-image', characterPromptCombination: 'replace', enableAspectRatio: false, isStyleCollapsed: true, checkedFrameNumbers: [], topPaneHeight: 440, leftPaneWidth: 570, autoCrop169: true });
        case NodeType.PROMPT_SEQUENCE_EDITOR: return JSON.stringify({ instruction: '', sourcePrompts: [], modifiedPrompts: [], leftPaneWidth: 500, checkedSourceFrameNumbers: [], selectedFrameNumber: null, targetLanguage: 'en', modificationModel: 'gemini-3-flash-preview', sceneContexts: {}, expandedSceneContexts: [] });
        // UPDATED DEFAULT FOR IMAGE EDITOR
        case NodeType.IMAGE_EDITOR: return JSON.stringify({ inputImages: [], prompt: '', outputImage: null, aspectRatio: '1:1', enableAspectRatio: false, enableOutpainting: false, outpaintingPrompt: '{main_prompt}. Fill the background with environment - fill in the white areas to naturally expand the image area of the original scene.', model: 'gemini-3-pro-image-preview', autoDownload: true, autoSaveImages: true, autoCrop169: false, leftPaneWidth: 400, topPaneHeight: 330 });
        case NodeType.GEMINI_CHAT: return JSON.stringify({ messages: [], currentInput: '', lastPrompt: '' });
        case NodeType.TRANSLATOR: return JSON.stringify({ targetLanguage: 'ru', inputText: '', translatedText: '', image: null });
        case NodeType.SCRIPT_GENERATOR: return JSON.stringify({ prompt: '', summary: '', detailedCharacters: [], scenes: [], targetLanguage: 'en' });
        case NodeType.SCRIPT_VIEWER: return '{}';
        case NodeType.REROUTE_DOT: return JSON.stringify({ type: null });
        case NodeType.DATA_READER: return JSON.stringify({ text: '', image: null });
        case NodeType.MEDIA_VIEWER: return JSON.stringify({ src: '', type: 'video', name: '', markers: [], volume: 0.4 });
        case NodeType.DATA_PROTECTION: return JSON.stringify({ score: 0, bits: 100, survivedWords: [] });
        case NodeType.POSE_CREATOR: return JSON.stringify({ joints: [], aspectRatio: '1:1', resolution: '1K', renderedImage: null, aiPrompt: '' });
        default: return '';
    }
};

export const getDuplicatedValueForNodeType = (node: Node): string => {
    const { type, value } = node;
    const emptyValue = getEmptyValueForNodeType(node);

    try {
        const parsedOriginal = JSON.parse(value || '{}');
        const parsedEmpty = JSON.parse(emptyValue);

        switch (type) {
             case NodeType.POSE_CREATOR:
                return JSON.stringify({
                    ...parsedEmpty,
                    joints: parsedOriginal.joints || parsedEmpty.joints,
                    aspectRatio: parsedOriginal.aspectRatio || parsedEmpty.aspectRatio,
                    resolution: parsedOriginal.resolution || parsedEmpty.resolution
                });
             case NodeType.VIDEO_EDITOR:
                return JSON.stringify({
                    ...parsedEmpty,
                    tracks: parsedOriginal.tracks || parsedEmpty.tracks,
                    totalDuration: parsedOriginal.totalDuration || 30,
                    mediaFiles: parsedOriginal.mediaFiles || []
                });
             case NodeType.PROMPT_PROCESSOR: return JSON.stringify({ inputPrompt: parsedOriginal.inputPrompt || '', prompt: '', safePrompt: parsedOriginal.safePrompt !== undefined ? parsedOriginal.safePrompt : true });
             case NodeType.VIDEO_PROMPT_PROCESSOR: return JSON.stringify({ inputPrompt: parsedOriginal.inputPrompt || '', prompt: '' });
             case NodeType.TRANSLATOR: return JSON.stringify({ ...parsedEmpty, targetLanguage: parsedOriginal.targetLanguage || 'ru' });
             case NodeType.IMAGE_EDITOR: return JSON.stringify({ ...parsedEmpty, aspectRatio: parsedOriginal.aspectRatio || '1:1', enableAspectRatio: parsedOriginal.enableAspectRatio !== undefined ? parsedOriginal.enableAspectRatio : false, enableOutpainting: parsedOriginal.enableOutpainting !== undefined ? parsedOriginal.enableOutpainting : false, outpaintingPrompt: parsedOriginal.outpaintingPrompt || '{main_prompt}. Fill the background with environment - fill in the white areas to naturally expand the image area of the original scene.', model: parsedOriginal.model || 'gemini-3-pro-image-preview', autoDownload: parsedOriginal.autoDownload !== undefined ? parsedOriginal.autoDownload : true, autoSaveImages: parsedOriginal.autoSaveImages !== undefined ? parsedOriginal.autoSaveImages : true, autoCrop169: parsedOriginal.autoCrop169 !== undefined ? parsedOriginal.autoCrop169 : false, leftPaneWidth: parsedOriginal.leftPaneWidth || 400, topPaneHeight: parsedOriginal.topPaneHeight || 330 });
             case NodeType.IMAGE_SEQUENCE_GENERATOR: return JSON.stringify({ ...parsedEmpty, prompts: [], characterConcepts: parsedOriginal.characterConcepts || [], aspectRatio: parsedOriginal.aspectRatio || '16:9', resolution: parsedOriginal.resolution || '1K', autoDownload: parsedOriginal.autoDownload || false, model: parsedOriginal.model || 'gemini-2.5-flash-image', topPaneHeight: parsedOriginal.topPaneHeight || 440, leftPaneWidth: parsedOriginal.leftPaneWidth || 570, enableAspectRatio: parsedOriginal.enableAspectRatio !== undefined ? parsedOriginal.enableAspectRatio : false, isStyleCollapsed: parsedOriginal.isStyleCollapsed !== undefined ? parsedOriginal.isStyleCollapsed : true, autoCrop169: parsedOriginal.autoCrop169 !== undefined ? parsedOriginal.autoCrop169 : true });
             case NodeType.CHARACTER_CARD: return JSON.stringify({ ...parsedEmpty, name: parsedOriginal.name, index: parsedOriginal.index, prompt: parsedOriginal.prompt, fullDescription: parsedOriginal.fullDescription, selectedRatio: parsedOriginal.selectedRatio });
             case NodeType.NOTE: return emptyValue;
             case NodeType.IMAGE_INPUT: return JSON.stringify(parsedOriginal);
             case NodeType.PROMPT_SEQUENCE_EDITOR: return JSON.stringify({ ...parsedEmpty, targetLanguage: parsedOriginal.targetLanguage, modificationModel: parsedOriginal.modificationModel, leftPaneWidth: parsedOriginal.leftPaneWidth || 500 });
             case NodeType.MEDIA_VIEWER: return emptyValue; // Return empty value for Media Viewer duplication
             case NodeType.DATA_PROTECTION: return emptyValue; // Reset game state on duplicate
             case NodeType.THREE_D_GENERATOR:
                return JSON.stringify({
                    ...parsedEmpty,
                    mode: parsedOriginal.mode || 'multiview_to_3d',
                    modelVersion: parsedOriginal.modelVersion || 'v2.5-20250123',
                    texture: parsedOriginal.texture !== undefined ? parsedOriginal.texture : true,
                    textureQuality: parsedOriginal.textureQuality || 'standard',
                    textureAlignment: parsedOriginal.textureAlignment || 'original_image',
                    pbr: parsedOriginal.pbr !== undefined ? parsedOriginal.pbr : true,
                    quadMesh: parsedOriginal.quadMesh !== undefined ? parsedOriginal.quadMesh : false,
                    prompt: parsedOriginal.prompt || ''
                });
            default: return emptyValue;
        }
    } catch (e) {
        return emptyValue;
    }
    // Ensure return
    return emptyValue;
};

export const getMinNodeSize = (nodeType: NodeType): { minWidth: number, minHeight: number } => {
    switch (nodeType) {
        case NodeType.THREE_D_GENERATOR: return { minWidth: 680, minHeight: 480 };
        case NodeType.POSE_CREATOR: return { minWidth: 600, minHeight: 800 };
        case NodeType.VIDEO_EDITOR: return { minWidth: 920, minHeight: 640 };
        case NodeType.TEXT_INPUT: return { minWidth: 460, minHeight: 300 };
        case NodeType.IMAGE_INPUT: return { minWidth: 520, minHeight: 920 };
        case NodeType.PROMPT_PROCESSOR: return { minWidth: 460, minHeight: 410 };
        case NodeType.PROMPT_SANITIZER: return { minWidth: 460, minHeight: 280 };
        case NodeType.VIDEO_PROMPT_PROCESSOR: return { minWidth: 460, minHeight: 410 };
        case NodeType.IMAGE_OUTPUT: return { minWidth: 520, minHeight: 700 };
        case NodeType.VIDEO_OUTPUT: return { minWidth: 460, minHeight: 680 };
        case NodeType.PROMPT_ANALYZER: return { minWidth: 460, minHeight: 1000 };
        case NodeType.CHARACTER_ANALYZER: return { minWidth: 460, minHeight: 500 };
        case NodeType.CHARACTER_GENERATOR: return { minWidth: 500, minHeight: 840 };
        case NodeType.CHARACTER_CARD: return { minWidth: 520, minHeight: 960 };
        case NodeType.IMAGE_ANALYZER: return { minWidth: 460, minHeight: 680 };
        case NodeType.IMAGE_EDITOR: return { minWidth: 1420, minHeight: 920 };
        case NodeType.IMAGE_SEQUENCE_GENERATOR: return { minWidth: 1400, minHeight: 920 };
        case NodeType.PROMPT_SEQUENCE_EDITOR: return { minWidth: 1300, minHeight: 920 };
        case NodeType.GEMINI_CHAT: return { minWidth: 400, minHeight: 640 };
        case NodeType.TRANSLATOR: return { minWidth: 380, minHeight: 640 };
        case NodeType.SCRIPT_GENERATOR: return { minWidth: 500, minHeight: 1000 };
        case NodeType.SCRIPT_VIEWER: return { minWidth: 500, minHeight: 600 };
        case NodeType.NOTE: return { minWidth: 460, minHeight: 660 };
        case NodeType.REROUTE_DOT: return { minWidth: 60, minHeight: 40 };
        case NodeType.DATA_READER: return { minWidth: 400, minHeight: 500 };
        case NodeType.MEDIA_VIEWER: return { minWidth: 480, minHeight: 320 };
        case NodeType.DATA_PROTECTION: return { minWidth: 800, minHeight: 600 };
        default: return { minWidth: 200, minHeight: 150 };
    }
};

export const PROXY_NODE_WIDTH = 160;
export const PROXY_NODE_HEIGHT = 48;
export const DETACHED_GHOST_WIDTH = 230;
export const DETACHED_GHOST_HEIGHT = 52;

export interface ProxyHandleDefinition {
    handleId?: string;
    type: 'text' | 'image' | 'character_data' | 'video' | 'audio' | null;
    title: string;
}

export const getProxyHandles = (node: Node, isInput: boolean): ProxyHandleDefinition[] => {
    if (isInput) {
        if (node.type === NodeType.IMAGE_EDITOR) {
            let isImageEditorSequential = false;
            let isSequentialEditingWithPrompts = false;
            try {
                const val = JSON.parse(node.value || '{}');
                isImageEditorSequential = !!(val.isSequenceMode && val.isSequentialCombinationMode);
                isSequentialEditingWithPrompts = !!(val.isSequenceMode && val.isSequentialEditingWithPrompts);
            } catch {}

            const handles: ProxyHandleDefinition[] = [];
            if (!isSequentialEditingWithPrompts) {
                handles.push({ handleId: 'image', type: 'image', title: 'Image' });
            }
            if (isImageEditorSequential) {
                handles.push({ handleId: 'image_b', type: 'image', title: 'Image B' });
            }
            handles.push({ handleId: 'text', type: 'text', title: 'Text' });
            return handles;
        } else if (node.type === NodeType.IMAGE_SEQUENCE_GENERATOR) {
            return [
                { handleId: 'character_data', type: 'character_data', title: 'Character Data Input' },
                { handleId: 'prompt_input', type: 'text', title: 'Text' }
            ];
        } else if (node.type === NodeType.PROMPT_SEQUENCE_EDITOR) {
            return [{ handleId: 'prompts_sequence', type: 'text', title: 'Prompts Sequence Input' }];
        } else if (node.type === NodeType.NOTE) {
            return [{ handleId: 'prompt_data', type: 'text', title: 'Prompt Input' }];
        } else if (node.type === NodeType.VIDEO_EDITOR) {
            return [
                { handleId: 'video', type: 'video', title: 'Video' },
                { handleId: 'audio', type: 'audio', title: 'Audio' },
                { handleId: 'image', type: 'image', title: 'Image' },
                { handleId: 'text', type: 'text', title: 'Text' }
            ];
        } else if (node.type === NodeType.CHARACTER_CARD) {
            return [{ handleId: undefined, type: 'text', title: 'Input' }];
        } else if (node.type === NodeType.THREE_D_GENERATOR) {
            return [
                { handleId: 'image', type: 'image', title: 'Image' },
                { handleId: 'text', type: 'text', title: 'Text' }
            ];
        } else {
            const inputType = getInputHandleType(node, undefined);
            if (inputType !== null || node.type === NodeType.REROUTE_DOT || node.type === NodeType.DATA_READER) {
                return [{ handleId: undefined, type: inputType, title: 'Input' }];
            }
            return [];
        }
    } else {
        const outputType = getOutputHandleType(node, undefined);
        if (node.type === NodeType.IMAGE_EDITOR) {
            return [{ handleId: undefined, type: 'image', title: 'Output' }];
        } else if (node.type === NodeType.IMAGE_INPUT || node.type === NodeType.IMAGE_ANALYZER) {
            return [
                { handleId: 'image', type: 'image', title: 'Image Output' },
                { handleId: 'text', type: 'text', title: 'Text Output' }
            ];
        } else if (node.type === NodeType.IMAGE_SEQUENCE_GENERATOR) {
            return [{ handleId: 'all_images', type: 'image', title: 'All Images' }];
        } else if (node.type === NodeType.CHARACTER_GENERATOR) {
            return [{ handleId: 'character-0', type: 'character_data', title: 'Characters' }];
        } else if (node.type === NodeType.NOTE) {
            return [
                { handleId: 'all_images', type: 'image', title: 'Images' },
                { handleId: 'all_captions', type: 'text', title: 'Captions' }
            ];
        } else if (node.type === NodeType.PROMPT_SEQUENCE_EDITOR) {
            return [{ handleId: 'all_data', type: 'text', title: 'All Data' }];
        } else if (node.type === NodeType.CHARACTER_CARD) {
            return [{ handleId: 'all_data', type: 'character_data', title: 'All Data' }];
        } else if (node.type === NodeType.SCRIPT_GENERATOR) {
            return [{ handleId: 'summary', type: 'text', title: 'Summary' }];
        } else if (outputType !== null || node.type === NodeType.REROUTE_DOT) {
            return [{ handleId: undefined, type: outputType, title: 'Output' }];
        }
        return [];
    }
};

export const getConnectionPoints = (fromNode: Node, toNode: Node, connection: Connection): { start: { x: number; y: number }, end: { x: number; y: number } } => {
    
    // Internal helper to keep logic consistent for external usage if needed
    const getHandlePosition = (node: Node, handleId: string | undefined, isInput: boolean): Point => {
        const isCollapsed = node.isCollapsed;
        if (node.type === NodeType.REROUTE_DOT) {
             let isRL = false;
             try { isRL = JSON.parse(node.value || '{}').direction === 'RL'; } catch {}
             return { x: node.position.x + (isInput ? (isRL ? node.width : 0) : (isRL ? 0 : node.width)), y: node.position.y + node.height / 2 };
        }

        const isProxy = Boolean(node.dockState);
        const isDetachedGhost = Boolean(node.isDetachedWindow);

        if (isProxy || isDetachedGhost) {
            const width = isDetachedGhost ? DETACHED_GHOST_WIDTH : PROXY_NODE_WIDTH;
            const height = isDetachedGhost ? DETACHED_GHOST_HEIGHT : PROXY_NODE_HEIGHT;
            const x = isInput ? 0 : width;

            const handles = getProxyHandles(node, isInput);
            let idx = -1;
            if (handles.length > 0) {
                idx = handles.findIndex(h => h.handleId === handleId || (h.handleId === undefined && !handleId));
                if (idx === -1) {
                    // Fallback to first handle so lines never float in the air
                    idx = 0;
                }
            }
            const count = Math.max(handles.length, 1);
            const step = height / (count + 1);
            const y = idx >= 0 ? (idx + 1) * step : height / 2;

            return { x: node.position.x + x, y: node.position.y + y };
        }
        
        const min = getMinNodeSize(node.type);
        const w = Math.max(node.width, min.minWidth);
        const h = isCollapsed ? COLLAPSED_NODE_HEIGHT : Math.max(node.height, min.minHeight);
        const x = isInput ? 0 : w;
        let y = h / 2;

        if (isCollapsed) {
            if (node.type === NodeType.CHARACTER_CARD && !isInput) {
                // Collapsed CHARACTER_CARD Handles
                const dataHandles = ['all_data', 'primary_data'];
                const propHandles = ['image', 'prompt', 'appearance', 'personality', 'clothing'];
                
                let activeHandles = [...dataHandles, ...propHandles];
                
                // --- NEW: Respect collapsedHandles property for coordinates ---
                if (node.collapsedHandles) {
                    activeHandles = dataHandles;
                }
                
                const handleIndex = activeHandles.indexOf(handleId || '');
                if (handleIndex !== -1) {
                    y = (handleIndex + 1) * (COLLAPSED_NODE_HEIGHT / (activeHandles.length + 1));
                } else {
                    y = COLLAPSED_NODE_HEIGHT / 2;
                }
            } else if (node.type === NodeType.VIDEO_EDITOR && isInput) {
                // Collapsed VIDEO_EDITOR Handles (match order in NodeHandles)
                // Order: Video, Audio, Image, Text
                const ids = ['video', 'audio', 'image', 'text'];
                const handleIndex = ids.indexOf(handleId || '');
                if (handleIndex !== -1) {
                     y = (handleIndex + 1) * (COLLAPSED_NODE_HEIGHT / (ids.length + 1));
                } else {
                     y = COLLAPSED_NODE_HEIGHT / 2;
                }
            } else if (node.type === NodeType.NOTE && !isInput) {
                let isRef = true;
                try {
                    const parsed = JSON.parse(node.value || '{}');
                    if (parsed.activeTab === 'note') isRef = false;
                } catch {}
                if (isRef) {
                    const handles = ['all_images', 'all_captions'];
                    const idx = handles.indexOf(handleId || '');
                    if (idx !== -1) {
                        y = (idx + 1) * (COLLAPSED_NODE_HEIGHT / (handles.length + 1));
                    } else {
                        y = COLLAPSED_NODE_HEIGHT / 2;
                    }
                } else {
                    y = COLLAPSED_NODE_HEIGHT / 2;
                }
            } else if (node.type === NodeType.THREE_D_GENERATOR && isInput) {
                const ids = ['image', 'text'];
                const handleIndex = ids.indexOf(handleId || 'image');
                if (handleIndex !== -1) {
                    y = (handleIndex + 1) * (COLLAPSED_NODE_HEIGHT / (ids.length + 1));
                } else {
                    y = COLLAPSED_NODE_HEIGHT / 2;
                }
            } else if (node.type === NodeType.NOTE && isInput) {
                y = COLLAPSED_NODE_HEIGHT / 2;
            } else {
                y = COLLAPSED_NODE_HEIGHT / 2;
            }
        } else {
            if (node.type === NodeType.IMAGE_EDITOR && isInput) {
                // PARSE NODE VALUE FOR MODES
                let topPaneHeight = 330;
                let isSeqCombo = false;
                let isSeqEditPrompts = false;
                
                try {
                     const val = JSON.parse(node.value || '{}');
                     if (val.topPaneHeight) topPaneHeight = val.topPaneHeight;
                     isSeqCombo = val.isSequenceMode && val.isSequentialCombinationMode;
                     isSeqEditPrompts = val.isSequenceMode && val.isSequentialEditingWithPrompts;
                } catch {}

                const topY = HEADER_HEIGHT + CONTENT_PADDING;
                
                if (handleId === 'image') {
                    if (isSeqEditPrompts) y = h / 2; // Fallback, visually hidden
                    else if (isSeqCombo) y = topY + (topPaneHeight * 0.25);
                    else y = topY + (topPaneHeight * 0.5);
                }
                else if (handleId === 'image_b') {
                    if (isSeqCombo) y = topY + (topPaneHeight * 0.75);
                    else if (isSeqEditPrompts) y = topY + (topPaneHeight * 0.5);
                    else y = h / 2; // Fallback
                }
                else if (handleId === 'text') {
                    // Bottom Section
                    const resizerHeight = 16;
                    const textTop = topY + topPaneHeight + resizerHeight;
                    // Remaining height
                    const textH = h - textTop - CONTENT_PADDING;
                    y = textTop + (textH / 2);
                }
            } else if (node.type === NodeType.IMAGE_SEQUENCE_GENERATOR && isInput) {
                let conceptsMode = 'normal';
                try {
                    const val = JSON.parse(node.value || '{}');
                    if (val.conceptsMode) conceptsMode = val.conceptsMode;
                } catch {}

                let conceptsHeight = 390; // Default Normal
                if (conceptsMode === 'collapsed') conceptsHeight = 37;
                else if (conceptsMode === 'expanded') conceptsHeight = h - HEADER_HEIGHT - CONTENT_PADDING;

                const topSectionTop = HEADER_HEIGHT + CONTENT_PADDING;
                
                if (handleId === 'character_data') {
                    y = topSectionTop + (conceptsHeight / 2);
                } else if (handleId === 'prompt_input') {
                    // If expanded, prompts hidden/pushed down
                    if (conceptsMode === 'expanded') {
                         y = h - 10; // Bottom edge
                    } else {
                        const gap = 8; // pt-2 in LeftPane
                        const bottomSectionTop = topSectionTop + conceptsHeight + gap;
                        y = bottomSectionTop + ((h - bottomSectionTop - CONTENT_PADDING) / 2);
                    }
                }
            } else if (node.type === NodeType.VIDEO_EDITOR && isInput) {
                // Video Editor Handles Layout
                // Header is ~40px
                const startY = HEADER_HEIGHT + 20; // 60px
                const step = 50;
                
                if (handleId === 'video') y = startY;           // 60px
                else if (handleId === 'audio') y = startY + step; // 110px
                else if (handleId === 'image') y = startY + step * 2; // 160px
                else if (handleId === 'text') y = startY + step * 3; // 210px
                else y = h / 2; // Fallback
            } else if (node.type === NodeType.IMAGE_INPUT && isInput) {
                y = HEADER_HEIGHT + 410;
            } else if (node.type === NodeType.IMAGE_INPUT && !isInput) {
                // Expanded IMAGE_INPUT Output Handles Calculation
                if (handleId === 'image') {
                    y = HEADER_HEIGHT + 410;
                } else if (handleId === 'text') {
                     y = h - 80;
                }
            } else if (node.type === NodeType.CHARACTER_CARD && !isInput) {
                const dataHandles = ['all_data', 'primary_data'];
                const propHandles = ['image', 'prompt', 'appearance', 'personality', 'clothing'];
                
                let activeHandles = [...dataHandles, ...propHandles];
                
                // Only show data handles if collapsedHandles is true
                if (node.collapsedHandles) {
                    activeHandles = dataHandles;
                }
                
                const contentHeight = h - HEADER_HEIGHT - 20;
                const step = contentHeight / (activeHandles.length + 1);
                
                const handleIndex = activeHandles.indexOf(handleId || '');
                if (handleIndex !== -1) {
                     y = HEADER_HEIGHT + (step * (handleIndex + 1));
                }
            } else if (node.type === NodeType.PROMPT_ANALYZER && !isInput) {
                try {
                    const parsed = JSON.parse(node.value || '{}');
                    const charCount = parsed.characters?.length || 0;
                    const total = 4 + charCount;
                    let idx = 0;
                    if (handleId === 'environment') idx = 0;
                    else if (handleId?.startsWith('character-')) idx = 1 + parseInt(handleId.split('-')[1]);
                    else if (handleId === 'action') idx = 1 + charCount;
                    else if (handleId === 'emotion') idx = 2 + charCount;
                    else if (handleId === 'style') idx = 3 + charCount;
                    y = HEADER_HEIGHT + CONTENT_PADDING + ((h - HEADER_HEIGHT - 60) / total) * (idx + 0.5);
                } catch {}
            } else if (node.type === NodeType.IMAGE_ANALYZER && !isInput) {
                 const contentHeight = h - HEADER_HEIGHT - 2 * CONTENT_PADDING;
                 const spacing = 8;
                 const paneHeight = (contentHeight - spacing) / 2;
                 const imagePaneTop = HEADER_HEIGHT + CONTENT_PADDING;
                 
                 if (handleId === 'image') {
                     y = imagePaneTop + paneHeight / 2;
                 } else if (handleId === 'text') {
                     y = imagePaneTop + paneHeight + spacing + paneHeight / 2;
                 }
            } else if (node.type === NodeType.NOTE && isInput) {
                let isRef = true;
                try {
                    const parsed = JSON.parse(node.value || '{}');
                    if (parsed.activeTab === 'note') isRef = false;
                } catch {}
                if (isRef) {
                    y = 80 + (h - 80) / 2;
                } else {
                    y = h / 2;
                }
            } else if (node.type === NodeType.NOTE && !isInput) {
                let isRef = true;
                try {
                    const parsed = JSON.parse(node.value || '{}');
                    if (parsed.activeTab === 'note') isRef = false;
                } catch {}
                if (isRef) {
                    const availableHeight = h - 80;
                    if (handleId === 'all_images') {
                        y = 80 + availableHeight * 0.33;
                    } else if (handleId === 'all_captions') {
                        y = 80 + availableHeight * 0.66;
                    } else {
                        y = 80 + availableHeight * 0.33;
                    }
                } else {
                    y = h / 2;
                }
            } else if (node.type === NodeType.THREE_D_GENERATOR && isInput) {
                if (handleId === 'text') {
                    y = h * 0.75;
                } else {
                    y = h * 0.35;
                }
            } else if (node.type === NodeType.THREE_D_GENERATOR && !isInput) {
                if (handleId === 'image') {
                    y = h * 0.65;
                } else {
                    y = h * 0.35;
                }
            }
        }
        return { x: node.position.x + x, y: node.position.y + y };
    };

    const start = getHandlePosition(fromNode, connection.fromHandleId, false);
    const end = getHandlePosition(toNode, connection.toHandleId, true);

    return { start, end };
};
```

## hooks/interactions/useHotkeys.ts

```typescript


import React, { useEffect, MutableRefObject } from 'react';
import { NodeType, Tool, Node } from '../../types';

interface UseHotkeysProps {
    selectedNodeIds: string[];
    setSelectedNodeIds: React.Dispatch<React.SetStateAction<string[]>>;
    nodesRef: MutableRefObject<Node[]>;
    groupsRef: MutableRefObject<any[]>;
    draggingInfoRef: MutableRefObject<any>;
    isTyping: boolean;
    handleSaveCanvas: () => void;
    handleLoadCanvas: () => void;
    copyNodeValue: (id: string) => void;
    copyGroup: (id: string) => void;
    handlePaste: (isAlternativeMode?: boolean) => void;
    handleToggleCatalog: () => void;
    handleOpenQuickSearch: (pos: {x: number, y: number}) => void;
    handleOpenQuickAdd: (position: {x: number, y: number}) => void; // Added
    deselectAllNodes: () => void;
    handleDuplicateNode: (id: string) => string | undefined;
    handleDuplicateNodeWithContent: (id: string) => string | undefined;
    deleteNodeAndConnections: (id: string) => void;
    requestDeleteNodes: (ids: string[], pos: {x: number, y: number}) => void;
    handleGroupSelection: () => void;
    handleToggleNodeCollapse: (id: string) => void;
    handleToggleNodePin: (id: string) => void;
    onAddNode: (type: NodeType, pos: {x: number, y: number}) => void;
    pointerPositionRef: MutableRefObject<{x: number, y: number}>;
    clientPointerPositionRef: MutableRefObject<{x: number, y: number}>;
    handleCloseAddNodeMenus: () => void;
    setIsSnapToGrid: React.Dispatch<React.SetStateAction<boolean>>;
    setLineStyle: React.Dispatch<React.SetStateAction<any>>;
    setIsSmartGuidesEnabled: React.Dispatch<React.SetStateAction<boolean>>;
    setActiveTool: (tool: Tool) => void;
    setIsShiftDown: (val: boolean) => void;
    setIsCtrlDown: (val: boolean) => void;
    setIsAltDown: (val: boolean) => void;
    setIsZDown: (val: boolean) => void;
    setSelectionRect: (val: any) => void;
    isRadialMenuOpen: boolean;
    setIsRadialMenuOpen: (val: boolean) => void;
    setRadialMenuPosition: (val: any) => void;
    radialMenuSelectedItem: NodeType | null;
    setRadialMenuSelectedItem: (val: any) => void;
    getTransformedPoint: (p: any) => any;
    radialMenuPosition: any;
    quickSlots: (NodeType | null)[];
    isConnectionQuickAddOpen: boolean;
    isInstantCloseEnabled: boolean;
    handleAlignNodes: (ids: string[], type: any) => void;
    onAddNodeCallback?: (type: NodeType, pos: any) => void;
    undoPosition: (nodes: Node[]) => void;
    redoPosition: (nodes: Node[]) => void;
    handleValueChange: (nodeId: string, value: string) => void;
    setIsHistoryPanelOpen: React.Dispatch<React.SetStateAction<boolean>>;
    setIsTaskQueuePanelOpen?: React.Dispatch<React.SetStateAction<boolean>>;
    handleCloseActiveTab?: () => void;
}

export const useHotkeys = (props: UseHotkeysProps) => {
    const {
        selectedNodeIds, setSelectedNodeIds, nodesRef, groupsRef, draggingInfoRef, isTyping,
        handleSaveCanvas, handleLoadCanvas, copyNodeValue, copyGroup, handlePaste,
        handleToggleCatalog, handleOpenQuickSearch, handleOpenQuickAdd, deselectAllNodes, handleDuplicateNode,
        handleDuplicateNodeWithContent, deleteNodeAndConnections, requestDeleteNodes,
        handleGroupSelection, handleToggleNodeCollapse, handleToggleNodePin, onAddNode, pointerPositionRef,
        clientPointerPositionRef, handleCloseAddNodeMenus, setIsSnapToGrid, setLineStyle,
        setIsSmartGuidesEnabled, setActiveTool, setIsShiftDown, setIsCtrlDown, setIsAltDown, setIsZDown,
        setSelectionRect, isRadialMenuOpen, setIsRadialMenuOpen, setRadialMenuPosition,
        radialMenuSelectedItem, setRadialMenuSelectedItem, getTransformedPoint, radialMenuPosition,
        quickSlots, isConnectionQuickAddOpen, isInstantCloseEnabled, handleAlignNodes,
        undoPosition, redoPosition, handleValueChange, setIsHistoryPanelOpen, setIsTaskQueuePanelOpen,
        handleCloseActiveTab
    } = props;

    useEffect(() => {
        const handleKeyDown = (e: KeyboardEvent) => {
            // Close Active Tab (Ctrl + W / Cmd + W)
            if ((e.ctrlKey || e.metaKey) && !e.shiftKey && !e.altKey && (e.code === 'KeyW' || e.key.toLowerCase() === 'w')) {
                e.preventDefault();
                e.stopPropagation();
                handleCloseActiveTab?.();
                return;
            }

            // FIX: Catalog (Ctrl + Space) needs to be checked BEFORE input filtering
            if ((e.ctrlKey || e.metaKey) && e.code === 'Space') { 
                e.preventDefault(); 
                handleToggleCatalog(); 
                return; 
            }

            // Settings (Ctrl + K)
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyK' && !e.shiftKey && !e.altKey) {
                e.preventDefault();
                window.dispatchEvent(new CustomEvent('open-settings', { detail: { toggle: true } }));
                return;
            }

            const target = e.target as HTMLElement;
            // Basic check if user is typing in an input
            if (target.tagName === 'INPUT' || target.tagName === 'TEXTAREA' || target.isContentEditable) return;

            // Do not handle global canvas hotkeys when connection quick add menu is open
            if (isConnectionQuickAddOpen) return;

            if (e.key === 'Shift' && !e.repeat) setIsShiftDown(true);
            if (e.key === 'Control' && !e.repeat) setIsCtrlDown(true);
            if (e.key === 'Alt' && !e.repeat) setIsAltDown(true);
            
            // Only trigger Z (Zoom) if we are NOT in multi-select mode (where Z becomes Undo)
            if (e.code === 'KeyZ' && !e.repeat && selectedNodeIds.length <= 1 && !e.ctrlKey && !e.metaKey) {
                setIsZDown(true);
            }

            // Spacebar for Quick Add Menu
            // Only triggers if no nodes are selected (avoids conflict with Media Player play/pause)
            if (e.code === 'Space' && !e.ctrlKey && !e.metaKey && !e.altKey && !e.shiftKey && selectedNodeIds.length === 0) {
                e.preventDefault();
                if (!e.repeat) {
                    handleOpenQuickAdd(clientPointerPositionRef.current);
                }
                return;
            }

            // Tab for Radial Menu
            if (e.code === 'Tab') {
                e.preventDefault();
                if (!isRadialMenuOpen) {
                    setRadialMenuPosition(clientPointerPositionRef.current);
                    setIsRadialMenuOpen(true);
                }
            }
            
            // Global Undo / Redo
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyZ') {
                e.preventDefault();
                if (e.shiftKey) {
                    redoPosition(nodesRef.current);
                } else {
                    undoPosition(nodesRef.current);
                }
                return;
            }
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyY') {
                e.preventDefault();
                redoPosition(nodesRef.current);
                return;
            }

            // Alignment Shortcuts (Override standard keys when 2+ nodes selected)
            if (selectedNodeIds.length > 1) {
                // With Modifiers (Ctrl/Cmd)
                if (e.ctrlKey || e.metaKey) {
                    // Overrides standard Duplicate (D) behavior for multi-select
                    if (e.code === 'KeyD') { e.preventDefault(); handleAlignNodes(selectedNodeIds, 'distribute-horizontal'); return; }
                    // Overrides standard or other mappings for E
                    if (e.code === 'KeyE') { e.preventDefault(); handleAlignNodes(selectedNodeIds, 'distribute-vertical'); return; }
                } 
                // Single Keys (No Ctrl/Alt/Meta, Shift allowed if not conflicting)
                else if (!e.ctrlKey && !e.metaKey && !e.altKey) {
                    switch(e.code) {
                        case 'KeyF': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'left'); return;
                        case 'KeyT': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'top'); return; // Overrides Text Input creation
                        case 'KeyB': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'bottom'); return;
                        case 'KeyR': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'right'); return;
                        case 'KeyE': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'center-x'); return;
                        case 'KeyD': e.preventDefault(); handleAlignNodes(selectedNodeIds, 'center-y'); return; // Overrides Duplicate
                        case 'KeyZ': e.preventDefault(); undoPosition(nodesRef.current); return; // Undo Alignment
                    }
                }
            } else {
                // Single Selection or No Selection Logic
                
                // Add Node (F)
                if (e.code === 'KeyF' && !e.ctrlKey && !e.metaKey && !e.altKey && !e.shiftKey) {
                    e.preventDefault();
                    handleOpenQuickSearch(clientPointerPositionRef.current);
                    return;
                }
            }

            // Full Screen (Shift + F)
            if (e.code === 'KeyF' && e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey) {
                e.preventDefault();
                if (!document.fullscreenElement) {
                    document.documentElement.requestFullscreen().catch(err => console.error(err));
                } else {
                    if (document.exitFullscreen) document.exitFullscreen();
                }
                return;
            }

            // Standard Alignment Shortcuts (Legacy or backup, keep for now if user reverts selection)
            // (Previous block handles 2+ selection logic authoritatively)

            // Save/Load/History
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyS') { e.preventDefault(); handleSaveCanvas(); return; }
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyO') { e.preventDefault(); handleLoadCanvas(); return; }
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyH' && !e.shiftKey && !e.altKey) { e.preventDefault(); setIsHistoryPanelOpen(prev => !prev); return; }
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyT' && !e.shiftKey && !e.altKey) { e.preventDefault(); setIsTaskQueuePanelOpen?.(prev => !prev); return; }

            // Copy/Paste
            if ((e.ctrlKey || e.metaKey) && !e.shiftKey && e.code === 'KeyC') {
                // Check for text selection first
                const selection = window.getSelection();
                if (selection && selection.toString().length > 0) {
                    // Allow browser default copy behavior (do not preventDefault)
                    return;
                }

                if (selectedNodeIds.length > 0) {
                    e.preventDefault();
                    const lastSelectedNodeId = selectedNodeIds[selectedNodeIds.length - 1];
                    copyNodeValue(lastSelectedNodeId);
                    return;
                } else if (draggingInfoRef.current && draggingInfoRef.current.type === 'group') {
                    e.preventDefault();
                    copyGroup(draggingInfoRef.current.id);
                    return;
                } else if (draggingInfoRef.current && draggingInfoRef.current.type === 'node') {
                    const draggedNodeId = draggingInfoRef.current.id;
                    const parentGroup = groupsRef.current.find((g: any) => g.nodeIds.includes(draggedNodeId));
                    if (parentGroup) {
                        e.preventDefault();
                        copyGroup(parentGroup.id);
                        return;
                    }
                }
            }
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyV') { 
                e.preventDefault(); 
                handlePaste(e.shiftKey); 
            }

            // Select All
            if ((e.ctrlKey || e.metaKey) && !e.shiftKey && e.code === 'KeyA') {
                e.preventDefault();
                setSelectedNodeIds(nodesRef.current.map(n => n.id));
                return;
            }

            // Deselect
            if (e.altKey && e.code === 'KeyA') { e.preventDefault(); deselectAllNodes(); return; }

            // Duplicate (Only if not caught by alignment 'D')
            if ((e.ctrlKey || e.metaKey) && e.code === 'KeyD' && selectedNodeIds.length > 0) {
                // Caught by distribute horizontal if >1 selection above
                e.preventDefault();
                if (!e.repeat) {
                    const newIds = selectedNodeIds.map(id => handleDuplicateNodeWithContent(id)).filter((id): id is string => !!id);
                    if (newIds.length > 0) setSelectedNodeIds(newIds);
                }
                return;
            }
            if (e.code === 'KeyD' && !(e.ctrlKey || e.metaKey) && selectedNodeIds.length > 0) {
                 // Caught by align center-y if >1 selection above
                e.preventDefault();
                if (!e.repeat) {
                    const newIds = selectedNodeIds.map(id => handleDuplicateNode(id)).filter((id): id is string => !!id);
                    if (newIds.length > 0) setSelectedNodeIds(newIds);
                }
                return;
            }

            // Delete
            if ((e.code === 'Delete' || e.code === 'KeyX') && selectedNodeIds.length > 0) { 
                e.preventDefault(); 
                if (e.shiftKey || isInstantCloseEnabled) {
                     selectedNodeIds.forEach(id => deleteNodeAndConnections(id));
                     setSelectedNodeIds([]);
                } else {
                     requestDeleteNodes(selectedNodeIds, clientPointerPositionRef.current);
                }
                return; 
            }

            // Collapse
            if (e.code === 'KeyH' && !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey) { e.preventDefault(); if (!e.repeat) selectedNodeIds.forEach(handleToggleNodeCollapse); return; }

            // Group / Gemini Chat Logic for 'G'
            if (e.code === 'KeyG' && !e.shiftKey && !e.ctrlKey && !e.altKey && !e.metaKey) { 
                e.preventDefault(); 
                if (!e.repeat) {
                    if (selectedNodeIds.length > 1) {
                        handleGroupSelection();
                    } else {
                        onAddNode(NodeType.GEMINI_CHAT, pointerPositionRef.current);
                        handleCloseAddNodeMenus();
                    }
                }
                return; 
            }
  
            // Quick Slots
            if (!e.ctrlKey && !e.metaKey && !e.altKey && !e.shiftKey && e.code.startsWith('Digit') && !isConnectionQuickAddOpen) {
                const digit = parseInt(e.code.replace('Digit', ''));
                if (digit >= 1 && digit <= 8) {
                    const nodeType = quickSlots[digit - 1];
                    if (nodeType) {
                        e.preventDefault();
                        if (!e.repeat) onAddNode(nodeType, pointerPositionRef.current);
                        return;
                    }
                }
            }

            // Node Creation Shortcuts
            let nodeTypeToAdd: NodeType | null = null;
            const code = e.code;
            if (e.ctrlKey && e.shiftKey) {
              switch(code) {
                case 'KeyA': nodeTypeToAdd = NodeType.CHARACTER_ANALYZER; break;
                case 'KeyC': nodeTypeToAdd = NodeType.CHARACTER_CARD; break;
              }
            } else if (e.shiftKey) {
              switch (code) {
                case 'KeyA': nodeTypeToAdd = NodeType.IMAGE_ANALYZER; break;
                case 'KeyI': nodeTypeToAdd = NodeType.IMAGE_EDITOR; break;
                case 'KeyC': nodeTypeToAdd = NodeType.CHARACTER_GENERATOR; break;
                case 'KeyR': nodeTypeToAdd = NodeType.DATA_READER; break;
                case 'KeyV': nodeTypeToAdd = NodeType.SCRIPT_VIEWER; break;
                case 'KeyQ': nodeTypeToAdd = NodeType.IMAGE_SEQUENCE_GENERATOR; break;
                case 'KeyT': nodeTypeToAdd = NodeType.THREE_D_GENERATOR; break;
                case 'KeyW': e.preventDefault(); if (!e.repeat) setIsSnapToGrid(prev => !prev); return;
                case 'KeyE': e.preventDefault(); if (!e.repeat) setLineStyle((prev: any) => prev === 'spaghetti' ? 'orthogonal' : 'spaghetti'); return;
                case 'KeyL': e.preventDefault(); if (!e.repeat) setIsSmartGuidesEnabled(prev => !prev); return;
                case 'KeyP': nodeTypeToAdd = NodeType.VIDEO_PROMPT_PROCESSOR; break;
                case 'KeyO': nodeTypeToAdd = NodeType.VIDEO_OUTPUT; break;
              }
            } else if (!e.ctrlKey && !e.metaKey && !e.altKey) {
                switch (code) {
                    case 'KeyT': nodeTypeToAdd = NodeType.TEXT_INPUT; break; // Note: 'T' is overridden for alignment if multi-selected
                    case 'KeyI': nodeTypeToAdd = NodeType.IMAGE_INPUT; break;
                    case 'KeyA': nodeTypeToAdd = NodeType.PROMPT_ANALYZER; break;
                    case 'KeyP': nodeTypeToAdd = NodeType.PROMPT_PROCESSOR; break;
                    case 'KeyO': nodeTypeToAdd = NodeType.IMAGE_OUTPUT; break;
                    case 'KeyM': 
                        // Conflict Fix: If a Media Viewer node is selected, M adds a marker (handled locally).
                        // Do NOT create a new node in that case.
                        const isMediaViewerSelected = selectedNodeIds.length === 1 && 
                            nodesRef.current.find(n => n.id === selectedNodeIds[0])?.type === NodeType.MEDIA_VIEWER;
                        
                        if (!isMediaViewerSelected) {
                            nodeTypeToAdd = NodeType.MEDIA_VIEWER; 
                        }
                        break;
                    case 'KeyL': nodeTypeToAdd = NodeType.TRANSLATOR; break;
                    case 'KeyN': nodeTypeToAdd = NodeType.NOTE; break;
                    case 'KeyQ': nodeTypeToAdd = NodeType.PROMPT_SEQUENCE_EDITOR; break;
                    case 'KeyE': nodeTypeToAdd = NodeType.VIDEO_EDITOR; break;
                }
            }
            if (nodeTypeToAdd) {
              e.preventDefault();
              if (!e.repeat) {
                onAddNode(nodeTypeToAdd, pointerPositionRef.current);
                handleCloseAddNodeMenus();
              }
              return;
            }
            if (e.metaKey) return;
            
            // Tools
            if (!e.shiftKey && !e.ctrlKey && !e.altKey) {
                switch (e.code) {
                    case 'KeyV': e.preventDefault(); setActiveTool('edit'); break;
                    case 'KeyC': e.preventDefault(); setActiveTool('cutter'); break;
                    case 'KeyS': e.preventDefault(); setActiveTool('selection'); break;
                    case 'KeyR': e.preventDefault(); setActiveTool('reroute'); break;
                }
            }
        };

        const handleKeyUp = (e: KeyboardEvent) => {
            if (e.key === 'Shift') {
                setIsShiftDown(false);
                setSelectionRect(null);
            }
            if (e.key === 'Control') setIsCtrlDown(false);
            if (e.key === 'Alt') setIsAltDown(false);
            if (e.code === 'KeyZ') setIsZDown(false);
            if (e.code === 'Tab') {
                if (isRadialMenuOpen) { 
                    if (radialMenuSelectedItem) {
                        onAddNode(radialMenuSelectedItem, getTransformedPoint(radialMenuPosition));
                    }
                    setIsRadialMenuOpen(false);
                    setRadialMenuSelectedItem(null);
                }
            }
        };

        const resetInteractionState = () => {
            setIsShiftDown(false); setIsCtrlDown(false); setIsAltDown(false); setIsZDown(false);
            setIsRadialMenuOpen(false); setRadialMenuSelectedItem(null); setSelectionRect(null);
        };

        window.addEventListener('keydown', handleKeyDown);
        window.addEventListener('keyup', handleKeyUp);
        window.addEventListener('blur', resetInteractionState);
        window.addEventListener('focus', resetInteractionState);
        document.addEventListener('visibilitychange', resetInteractionState);
        
        return () => {
            window.removeEventListener('keydown', handleKeyDown);
            window.removeEventListener('keyup', handleKeyUp);
            window.removeEventListener('blur', resetInteractionState);
            window.removeEventListener('focus', resetInteractionState);
            document.removeEventListener('visibilitychange', resetInteractionState);
        };
    }, [selectedNodeIds, nodesRef, draggingInfoRef, isTyping, handleSaveCanvas, handleLoadCanvas, copyNodeValue, copyGroup, handlePaste, handleToggleCatalog, handleOpenQuickSearch, handleOpenQuickAdd, deselectAllNodes, handleDuplicateNode, handleDuplicateNodeWithContent, deleteNodeAndConnections, requestDeleteNodes, handleGroupSelection, handleToggleNodeCollapse, onAddNode, pointerPositionRef, clientPointerPositionRef, handleCloseAddNodeMenus, setIsSnapToGrid, setLineStyle, setIsSmartGuidesEnabled, setActiveTool, setIsShiftDown, setIsCtrlDown, setIsAltDown, setIsZDown, setSelectionRect, isRadialMenuOpen, setIsRadialMenuOpen, setRadialMenuPosition, radialMenuSelectedItem, setRadialMenuSelectedItem, getTransformedPoint, radialMenuPosition, quickSlots, isConnectionQuickAddOpen, isInstantCloseEnabled, handleAlignNodes, undoPosition, redoPosition, handleValueChange, handleCloseActiveTab]);
};
```

## components/nodes/image-input/types.ts

```typescript
export interface ImageInputCropRect {
    x: number; // 0..1 normalized
    y: number; // 0..1 normalized
    width: number; // 0..1 normalized
    height: number; // 0..1 normalized
}

export type ImageInputMode = 'full' | 'single' | 'grid' | 'batch' | 'frames';
export type ImageBatchSubMode = 'crop' | 'grid';
export type ImageGridBorderMode = 'inner' | 'all';

export interface ImageInputFrameItem {
    id: string;
    rect: ImageInputCropRect;
    name?: string;
    cols?: number; // horizontal grid subdivisions (>= 1, default 1)
    rows?: number; // vertical grid subdivisions (>= 1, default 1)
    colDividers?: number[]; // normalized split points [x1, x2, ..., x_{cols-1}] in 0..1 range within frame rect
    rowDividers?: number[]; // normalized split points [y1, y2, ..., y_{rows-1}] in 0..1 range within frame rect
}

export interface ImageInputFrameAssetItem {
    globalIndex: number;
    frameIndex: number;
    frameId: string;
    subIndex: number;
    totalInFrame: number;
    row: number;
    col: number;
    name: string;
    frameName: string;
    rect: ImageInputCropRect;
    cols: number;
    rows: number;
}

export interface ImageInputFramesConfig {
    frames: ImageInputFrameItem[];
    selectedFrameIndex?: number;
    includeOriginal?: boolean;
    assetName?: string;
}

export interface ImageInputGridConfig {
    cols: number; // default 2 (X)
    rows: number; // default 1 (Y)
    bounds?: ImageInputCropRect; // optional outer bounds inside image (default full: 0,0, 1,1)
    selectedCells?: number[]; // optional active cell indices (0-based)
    enableBorder?: boolean; // toggle border thickness/cut-off
    borderWidth?: number; // border thickness in pixels (e.g., 0..200)
    borderMode?: ImageGridBorderMode; // 'inner' (only inner frames/gutters) | 'all' (all borders: inner and outer)
    customDividers?: boolean; // toggle editable custom table-like row & column dividers
    colDividers?: number[]; // normalized split points [x1, x2, ..., x_{cols-1}] in 0..1 range within bounds
    rowDividers?: number[]; // normalized split points [y1, y2, ..., y_{rows-1}] in 0..1 range within bounds
    includeOriginal?: boolean; // include uncropped original image in ZIP (default true)
    assetName?: string; // default "Asset_Name"
}

export interface ImageBatchItem {
    id: string;
    name: string;
    dataUrl: string;
    thumbnailUrl?: string;
    width?: number;
    height?: number;
    size?: number;
    cropRect?: ImageInputCropRect;
    gridConfig?: ImageInputGridConfig;
}

export interface ImageInputBatchConfig {
    subMode: ImageBatchSubMode; // 'crop' | 'grid'
    folderStructure?: 'per_image' | 'flat';
    includeOriginal?: boolean; // include original/uncropped image in each folder (default true)
    assetName?: string; // default "Asset_Name"
    individualGridSettings?: boolean; // toggle individual grid/table boundaries per image
}

export interface BatchResultFileItem {
    name: string;
    type: 'original' | 'crop' | 'slice';
    dataUrl: string;
    folderName?: string;
    size?: number;
    row?: number;
    col?: number;
    sliceIndex?: number;
    width?: number;
    height?: number;
}

export interface BatchResultFolder {
    name: string;
    imageIndex: number;
    sourceImageName: string;
    files: BatchResultFileItem[];
}

export interface BatchResultData {
    zipBlob: Blob;
    totalImages: number;
    totalSlices: number;
    timestamp: string;
    filename: string;
    folders?: BatchResultFolder[];
}

export interface ImageInputValue {
    image: string | null;
    prompt?: string;
    mode?: ImageInputMode; // 'full' | 'single' | 'grid' | 'batch' | 'frames'
    cropRect?: ImageInputCropRect | null;
    croppedImage?: string | null; // Thumbnail of cropped region for fast UI
    grid?: ImageInputGridConfig;
    framesConfig?: ImageInputFramesConfig;
    frameImages?: string[]; // Thumbnails of multiple frames
    batchConfig?: ImageInputBatchConfig;
    batchFiles?: ImageBatchItem[];
    extractedImages?: string[]; // Thumbnails of grid cells
    showSlicesDrawer?: boolean;
    showControls?: boolean;
}
```

## components/nodes/image-editor/types.ts

```typescript


export interface ImageEditorState {
    inputImages: string[];
    inputImagesB: string[];
    prompt: string;
    outputImage: string | null;
    enableOutpainting: boolean;
    outpaintingPrompt: string;
    model: string;
    aspectRatio: string;
    enableAspectRatio: boolean;
    quality?: string;
    outputFormat?: string;
    size?: string;
    autoCrop169: boolean;
    leftPaneWidth: number;
    topPaneHeight: number;
    resolution: string;
    isSequenceMode: boolean;
    isSequentialCombinationMode: boolean;
    isSequentialPromptMode: boolean; 
    isSequentialEditingWithPrompts: boolean; // New mode
    framePrompts: Record<number, string>;
    sequenceOutputs: Array<{ status: string; thumbnail: string | null }>;
    checkedSequenceOutputIndices: number[];
    autoDownload: boolean;
    autoSaveImages: boolean;
    createZip: boolean; // New property
    checkedInputIndices: number[];
    selectedSourceFrameIndex?: number | null; // Added for selection tracking
}

export const DEFAULT_EDITOR_STATE: ImageEditorState = {
    inputImages: [],
    inputImagesB: [],
    prompt: '',
    outputImage: null,
    enableOutpainting: false,
    outpaintingPrompt: '{main_prompt}. Fill the background with environment - fill in the white areas to naturally expand the image area of the original scene.',
    model: 'gemini-3-pro-image-preview', 
    aspectRatio: '1:1', // Default 1:1
    enableAspectRatio: false,
    quality: 'high',
    outputFormat: 'png',
    size: '1024x1024',
    autoCrop169: false, // Default disabled
    leftPaneWidth: 400,
    topPaneHeight: 330,
    resolution: '1K',
    isSequenceMode: false,
    isSequentialCombinationMode: false,
    isSequentialPromptMode: false,
    isSequentialEditingWithPrompts: false, // Default false
    framePrompts: {},
    sequenceOutputs: [],
    checkedSequenceOutputIndices: [],
    autoDownload: true, // Default enabled
    autoSaveImages: true,
    createZip: false, // Default false
    checkedInputIndices: [],
    selectedSourceFrameIndex: null
};

export interface ImageSlot {
    type: 'local' | 'connected';
    src: string | null;
    index: number;
}

// Layout Constants
export const MIN_LEFT_PANE_WIDTH = 400;
export const MIN_RIGHT_PANE_WIDTH = 700;
export const MIN_TOP_PANE_HEIGHT = 330;
export const MIN_BOTTOM_PANE_HEIGHT = 180;
export const MIN_BOTTOM_PANE_HEIGHT_WITH_PREVIEW = 450;
```

## components/nodes/video-editor/types.ts

```typescript


export interface MediaFile {
    id: string;
    type: 'video' | 'image' | 'audio' | 'text' | 'folder';
    src: string; // Empty for folders
    name: string;
    parentId: string | null;
    thumbnail?: string; // Small base64 preview
    isLinked?: boolean; // Indicates if this file comes from an upstream node
}

export interface VideoClip {
    id: string;
    type: 'video' | 'image' | 'audio';
    src: string;
    start: number; // Start time on timeline (seconds)
    duration: number; // Duration of clip on timeline (seconds)
    offset: number; // Start offset within source media (seconds) (for video trimming)
    layer: number; // Track index (0 is bottom)
    name: string;
    thumbnail?: string;
}

export interface VideoTrack {
    id: number;
    name: string;
    type: 'video' | 'audio';
    isMuted: boolean;
    isVisible: boolean;
}

export interface VideoEditorState {
    currentTime: number;
    totalDuration: number;
    clips: VideoClip[];
    tracks: VideoTrack[];
    mediaFiles: MediaFile[]; // Project Bin
    isPlaying: boolean;
    zoom: number; // Pixels per second
    selectedClipId: string | null;
    scrollLeft: number;
    
    // Explorer UI State
    mediaPanelWidth: number;
    currentFolderId: string | null;
    viewMode: 'grid' | 'list';
}
```

## components/nodes/media-viewer/types.ts

```typescript

import React from 'react';

export interface MediaMarker {
    id: string;
    time: number;
    label: string;
    color: string;
}

export interface MediaState {
    src: string;
    type: 'video' | 'audio';
    name: string;
    currentTime?: number;
    volume?: number;
    isPlaying?: boolean;
    markers?: MediaMarker[];
}

export interface MediaControlsProps {
    isPlaying: boolean;
    currentTime: number;
    duration: number;
    volume: number;
    markers: MediaMarker[];
    onTogglePlay: () => void;
    onStop: () => void;
    onSeek: (time: number) => void;
    onVolumeChange: (volume: number) => void;
    onClear: () => void;
    onAddMarker: () => void;
    onUpdateMarker: (id: string, updates: Partial<MediaMarker>) => void;
    onDeleteMarker: (id: string) => void;
    onDeleteAllMarkers: () => void; 
    onSaveMarkers: () => void;
    onLoadMarkers: () => void;
    onSelect?: () => void; // New Prop
    disabled?: boolean;
    t: (key: string) => string;
}

export interface AudioPlayerProps {
    src: string;
    name: string;
    mediaRef: React.RefObject<HTMLAudioElement>;
    audioData: Float32Array | null;
    analyser: AnalyserNode | null;
    currentTime: number;
    duration: number;
    isPlaying: boolean;
    volume: number;
    markers: MediaMarker[]; 
    onSeek: (time: number) => void;
    onVolumeChange: (vol: number) => void;
    onTimeUpdate: () => void;
    onLoadedMetadata: () => void;
    onEnded: () => void;
    onClear: (e?: React.MouseEvent) => void;
    onRelink: (e?: React.MouseEvent) => void;
    onSelect?: () => void; // New Prop
    t: (key: string) => string;
}

export interface WaveformDisplayProps {
    audioData: Float32Array | null;
    currentTime: number;
    duration: number;
    isPlaying: boolean;
    markers: MediaMarker[]; 
    onSeek: (time: number) => void;
    onSelect?: () => void; // Added for click handling
}
```

## components/nodes/character-card/types.ts

```typescript

export interface CharacterData {
    id: string;
    name: string;
    index: string;
    image: string | null;
    thumbnails: Record<string, string | null>;
    selectedRatio: string;
    prompt: string;
    additionalPrompt?: string;
    fullDescription: string;
    targetLanguage?: string;
    isOutput?: boolean;
    isActive?: boolean; // Controls if the card is included in output and editable
    isDescriptionCollapsed?: boolean;
    isImageCollapsed?: boolean; // New: Collapse state for image area
    isPromptCollapsed?: boolean; // New: Collapse state for prompt area (includes modification request)
    // Internal fields for drag/drop
    imageSources?: Record<string, string | null>;
    _fullResActive?: string | null;
}
```

## components/nodes/gemini-chat/types.ts

```typescript

export interface ChatMessage {
    role: string;
    content: string;
    images?: string[];
    groundingMetadata?: any;
}

export interface ChatAttachment {
    name: string;
    type: string;
    data: string;
}

export interface ChatNodeState {
    messages: ChatMessage[];
    currentInput: string;
    style: string;
    attachments: ChatAttachment[];
    model: string;
    lastPrompt?: string;
    useSearch: boolean;
}
```

## components/nodes/pose-creator/RigLogic.ts

```typescript

import { Point } from '../../../types';

export interface Joint {
    id: number;
    name: string;
    x: number;
    y: number;
    color: string;
    parent?: number;
    isFixed?: boolean;
}

export interface Bone {
    from: number;
    to: number;
    color: string;
}

// Initial Keypoints based on OpenPose
export const INITIAL_JOINTS: Joint[] = [
    { id: 0, name: 'Nose', x: 0.5, y: 0.15, color: '#ff0000' },
    { id: 1, name: 'Neck', x: 0.5, y: 0.25, color: '#ff5500', isFixed: true },
    { id: 2, name: 'RShoulder', x: 0.4, y: 0.25, color: '#ffaa00', parent: 1 },
    { id: 3, name: 'RElbow', x: 0.35, y: 0.4, color: '#ffff00', parent: 2 },
    { id: 4, name: 'RWrist', x: 0.3, y: 0.55, color: '#aaff00', parent: 3 },
    { id: 5, name: 'LShoulder', x: 0.6, y: 0.25, color: '#55ff00', parent: 1 },
    { id: 6, name: 'LElbow', x: 0.65, y: 0.4, color: '#00ff00', parent: 5 },
    { id: 7, name: 'LWrist', x: 0.7, y: 0.55, color: '#00ff55', parent: 6 },
    { id: 8, name: 'RHip', x: 0.45, y: 0.55, color: '#00ffaa', parent: 1 },
    { id: 9, name: 'RKnee', x: 0.45, y: 0.75, color: '#00ffff', parent: 8 },
    { id: 10, name: 'RAnkle', x: 0.45, y: 0.95, color: '#00aaff', parent: 9 },
    { id: 11, name: 'LHip', x: 0.55, y: 0.55, color: '#0055ff', parent: 1 },
    { id: 12, name: 'LKnee', x: 0.55, y: 0.75, color: '#0000ff', parent: 11 },
    { id: 13, name: 'LAnkle', x: 0.55, y: 0.95, color: '#5500ff', parent: 12 },
    { id: 14, name: 'REye', x: 0.48, y: 0.13, color: '#aa00ff', parent: 0 },
    { id: 15, name: 'LEye', x: 0.52, y: 0.13, color: '#ff00ff', parent: 0 },
    { id: 16, name: 'REar', x: 0.45, y: 0.14, color: '#ff00aa', parent: 14 },
    { id: 17, name: 'LEar', x: 0.55, y: 0.14, color: '#ff0055', parent: 15 },
];

export const BONES: Bone[] = [
    { from: 1, to: 2, color: '#ffaa00' }, { from: 2, to: 3, color: '#ffff00' }, { from: 3, to: 4, color: '#aaff00' }, // R Arm
    { from: 1, to: 5, color: '#55ff00' }, { from: 5, to: 6, color: '#00ff00' }, { from: 6, to: 7, color: '#00ff55' }, // L Arm
    { from: 1, to: 8, color: '#00ffaa' }, { from: 8, to: 9, color: '#00ffff' }, { from: 9, to: 10, color: '#00aaff' }, // R Leg
    { from: 1, to: 11, color: '#0055ff' }, { from: 11, to: 12, color: '#0000ff' }, { from: 12, to: 13, color: '#5500ff' }, // L Leg
    { from: 1, to: 0, color: '#ff5500' }, // Neck to Nose
    { from: 0, to: 14, color: '#aa00ff' }, { from: 14, to: 16, color: '#ff00aa' }, // R Eye
    { from: 0, to: 15, color: '#ff00ff' }, { from: 15, to: 17, color: '#ff0055' }, // L Eye
];

// Inverse Kinematics helper (simplified FABRIK for 2D limbs)
export const solveIK = (
    chain: Joint[], 
    target: Point, 
    iterations: number = 5
) => {
    if (chain.length < 2) return chain;

    const lengths: number[] = [];
    for (let i = 0; i < chain.length - 1; i++) {
        lengths.push(Math.hypot(chain[i+1].x - chain[i].x, chain[i+1].y - chain[i].y));
    }

    const rootPos = { x: chain[0].x, y: chain[0].y };
    const totalLength = lengths.reduce((a, b) => a + b, 0);
    const distToTarget = Math.hypot(target.x - rootPos.x, target.y - rootPos.y);

    // Case: Target unreachable
    if (distToTarget > totalLength) {
        for (let i = 0; i < chain.length - 1; i++) {
            const dx = target.x - chain[i].x;
            const dy = target.y - chain[i].y;
            const d = Math.hypot(dx, dy);
            const ratio = lengths[i] / d;
            chain[i+1].x = chain[i].x + dx * ratio;
            chain[i+1].y = chain[i].y + dy * ratio;
        }
        return chain;
    }

    // Case: Target reachable (FABRIK loop)
    for (let it = 0; it < iterations; it++) {
        // Backward pass
        chain[chain.length - 1].x = target.x;
        chain[chain.length - 1].y = target.y;
        for (let i = chain.length - 2; i >= 0; i--) {
            const dx = chain[i].x - chain[i+1].x;
            const dy = chain[i].y - chain[i+1].y;
            const d = Math.hypot(dx, dy);
            const ratio = lengths[i] / d;
            chain[i].x = chain[i+1].x + dx * ratio;
            chain[i].y = chain[i+1].y + dy * ratio;
        }

        // Forward pass
        chain[0].x = rootPos.x;
        chain[0].y = rootPos.y;
        for (let i = 0; i < chain.length - 1; i++) {
            const dx = chain[i+1].x - chain[i].x;
            const dy = chain[i+1].y - chain[i].y;
            const d = Math.hypot(dx, dy);
            const ratio = lengths[i] / d;
            chain[i+1].x = chain[i].x + dx * ratio;
            chain[i+1].y = chain[i].y + dy * ratio;
        }
    }

    return chain;
};
```

## components/nodes/mini-games/types.ts

```typescript
export type MiniGameId = 
    | 'hub'
    | 'data_defender'
    | 'neuro_2048'
    | 'neural_snake'
    | 'quantum_hopper'
    | 'memory_matrix'
    | 'cyber_arkanoid'
    | 'cyber_tetris';

export interface GameInfo {
    id: MiniGameId;
    title: string;
    titleRu: string;
    category: 'strategy' | 'puzzle' | 'arcade' | 'reflex';
    categoryRu: string;
    tag: string;
    description: string;
    descriptionRu: string;
    icon: string;
    difficulty: 'Easy' | 'Medium' | 'Hard' | 'Adaptive';
    difficultyRu: 'Легко' | 'Средне' | 'Сложно' | 'Адаптивно';
    accentColor: string;
}

export interface MiniGameProps {
    onBackToHub: () => void;
    audio: ReturnType<typeof import('./useGameAudio').useGameAudio>;
    upstreamText?: string;
    onOutputText?: (text: string) => void;
    highScores: Record<string, number>;
    onUpdateHighScore: (gameId: string, score: number) => void;
    savedState?: any;
    onSaveState?: (state: any) => void;
    onClearState?: () => void;
    isNewGameRequested?: boolean;
}
```

## components/nodes/prompt-sequence/Constants.ts

```typescript


export const CARD_EXPANDED_HEIGHT = 260;
export const CARD_EXPANDED_HEIGHT_NO_VIDEO = 180;
export const CARD_COLLAPSED_HEIGHT = 44;
export const SCENE_HEADER_HEIGHT = 36;
export const SCENE_CONTEXT_HEIGHT = 160;
export const SCENE_CONTEXT_COLLAPSED_HEIGHT = 32;

export const SHOT_TYPE_INSTRUCTIONS: Record<string, string> = {
    'WS': "Integrate the character/object with a Wide Shot (WS) into the scene and action. Show the environment.",
    'MS': "Integrate the character/object with a Medium Shot (MS) into the scene.",
    'CU': "Integrate the character/object with a Close-Up (CU) into the scene.",
    'ECU': "Integrate the character/object with an Extreme Close-Up (ECU) into the scene. Maximum detail.",
    'LS': "Integrate the character/object with a Long Shot (LS) into the scene to show scale."
};
```

## components/nodes/image-sequence/Constants.ts

```typescript


export const CARD_EXPANDED_HEIGHT = 260;
export const CARD_EXPANDED_HEIGHT_NO_VIDEO = 180;
export const CARD_COLLAPSED_HEIGHT = 44;
export const SCENE_HEADER_HEIGHT = 36;
export const GRID_ITEM_WIDTH = 200;
export const GRID_ITEM_HEIGHT = 200;
export const GRID_GAP = 16;
export const SCENE_CONTEXT_HEIGHT = 160;
export const SCENE_CONTEXT_COLLAPSED_HEIGHT = 32;

export const SHOT_TYPE_INSTRUCTIONS: Record<string, string> = {
    'WS': "Integrate the character/object with a Wide Shot (WS) into the scene and action. Show the environment.",
    'MS': "Integrate the character/object with a Medium Shot (MS) into the scene.",
    'CU': "Integrate the character/object with a Close-Up (CU) into the scene.",
    'ECU': "Integrate the character/object with an Extreme Close-Up (ECU) into the scene. Maximum detail.",
    'LS': "Integrate the character/object with a Long Shot (LS) into the scene to show scale."
};
```

## components/settings/appearance/panelAnimationDefinitions.ts

```typescript
import React from 'react';
import { PanelAnimation, Theme } from '../../../types';

export interface ThemeAnimationPalette {
  primary: string;
  secondary: string;
  highlight: string;
  dim: string;
  glow: string;
  subtleGlow: string;
  waveGradient: string[];
  auroraGradient: string[];
  neonStops: string[];
  svgStroke: string;
  svgFill: string;
  particleColor: string;
}

export const THEME_ANIMATION_PALETTES: Record<Theme, ThemeAnimationPalette> = {
  cyan: {
    primary: '#22d3ee',
    secondary: '#0891b2',
    highlight: '#67e8f9',
    dim: 'rgba(34, 211, 238, 0.10)',
    glow: 'rgba(34, 211, 238, 0.40)',
    subtleGlow: 'rgba(34, 211, 238, 0.16)',
    waveGradient: ['rgba(8, 145, 178, 0.05)', 'rgba(34, 211, 238, 0.18)', 'rgba(103, 232, 249, 0.28)', 'rgba(34, 211, 238, 0.18)', 'rgba(8, 145, 178, 0.05)'],
    auroraGradient: ['rgba(8, 145, 178, 0.25)', 'rgba(6, 182, 212, 0.35)', 'rgba(45, 212, 191, 0.35)', 'rgba(56, 189, 248, 0.30)'],
    neonStops: ['#0891b2', '#22d3ee', '#67e8f9', '#22d3ee', '#0891b2'],
    svgStroke: '#22d3ee',
    svgFill: 'rgba(34, 211, 238, 0.20)',
    particleColor: '#67e8f9',
  },
  orange: {
    primary: '#fb923c',
    secondary: '#ea580c',
    highlight: '#fed7aa',
    dim: 'rgba(251, 146, 60, 0.10)',
    glow: 'rgba(251, 146, 60, 0.40)',
    subtleGlow: 'rgba(251, 146, 60, 0.16)',
    waveGradient: ['rgba(234, 88, 12, 0.05)', 'rgba(251, 146, 60, 0.18)', 'rgba(254, 215, 170, 0.28)', 'rgba(251, 146, 60, 0.18)', 'rgba(234, 88, 12, 0.05)'],
    auroraGradient: ['rgba(194, 65, 12, 0.25)', 'rgba(234, 88, 12, 0.35)', 'rgba(251, 146, 60, 0.35)', 'rgba(245, 158, 11, 0.30)'],
    neonStops: ['#ea580c', '#fb923c', '#fed7aa', '#fb923c', '#ea580c'],
    svgStroke: '#fb923c',
    svgFill: 'rgba(251, 146, 60, 0.20)',
    particleColor: '#fed7aa',
  },
  pink: {
    primary: '#f472b6',
    secondary: '#db2777',
    highlight: '#fbcfe8',
    dim: 'rgba(244, 114, 182, 0.10)',
    glow: 'rgba(244, 114, 182, 0.40)',
    subtleGlow: 'rgba(244, 114, 182, 0.16)',
    waveGradient: ['rgba(219, 39, 119, 0.05)', 'rgba(244, 114, 182, 0.18)', 'rgba(251, 207, 232, 0.28)', 'rgba(244, 114, 182, 0.18)', 'rgba(219, 39, 119, 0.05)'],
    auroraGradient: ['rgba(190, 24, 93, 0.25)', 'rgba(219, 39, 119, 0.35)', 'rgba(244, 114, 182, 0.35)', 'rgba(168, 85, 247, 0.30)'],
    neonStops: ['#db2777', '#f472b6', '#fbcfe8', '#f472b6', '#db2777'],
    svgStroke: '#f472b6',
    svgFill: 'rgba(244, 114, 182, 0.20)',
    particleColor: '#fbcfe8',
  },
  gray: {
    primary: '#e4e4e7',
    secondary: '#71717a',
    highlight: '#ffffff',
    dim: 'rgba(228, 228, 231, 0.08)',
    glow: 'rgba(228, 228, 231, 0.35)',
    subtleGlow: 'rgba(228, 228, 231, 0.14)',
    waveGradient: ['rgba(113, 113, 122, 0.05)', 'rgba(228, 228, 231, 0.16)', 'rgba(255, 255, 255, 0.26)', 'rgba(228, 228, 231, 0.16)', 'rgba(113, 113, 122, 0.05)'],
    auroraGradient: ['rgba(82, 82, 91, 0.25)', 'rgba(161, 161, 170, 0.30)', 'rgba(212, 212, 216, 0.35)', 'rgba(113, 113, 122, 0.25)'],
    neonStops: ['#52525b', '#a1a1aa', '#ffffff', '#a1a1aa', '#52525b'],
    svgStroke: '#d4d4d8',
    svgFill: 'rgba(228, 228, 231, 0.18)',
    particleColor: '#ffffff',
  },
  lime: {
    primary: '#a3e635',
    secondary: '#65a30d',
    highlight: '#d9f99d',
    dim: 'rgba(163, 230, 53, 0.10)',
    glow: 'rgba(163, 230, 53, 0.40)',
    subtleGlow: 'rgba(163, 230, 53, 0.16)',
    waveGradient: ['rgba(101, 163, 13, 0.05)', 'rgba(163, 230, 53, 0.18)', 'rgba(217, 249, 157, 0.28)', 'rgba(163, 230, 53, 0.18)', 'rgba(101, 163, 13, 0.05)'],
    auroraGradient: ['rgba(77, 124, 15, 0.25)', 'rgba(101, 163, 13, 0.35)', 'rgba(163, 230, 53, 0.35)', 'rgba(202, 138, 4, 0.30)'],
    neonStops: ['#65a30d', '#a3e635', '#d9f99d', '#a3e635', '#65a30d'],
    svgStroke: '#a3e635',
    svgFill: 'rgba(163, 230, 53, 0.20)',
    particleColor: '#d9f99d',
  },
  purple: {
    primary: '#a78bfa',
    secondary: '#7c3aed',
    highlight: '#ede9fe',
    dim: 'rgba(167, 139, 250, 0.10)',
    glow: 'rgba(167, 139, 250, 0.40)',
    subtleGlow: 'rgba(167, 139, 250, 0.16)',
    waveGradient: ['rgba(124, 58, 237, 0.05)', 'rgba(167, 139, 250, 0.18)', 'rgba(237, 233, 254, 0.28)', 'rgba(167, 139, 250, 0.18)', 'rgba(124, 58, 237, 0.05)'],
    auroraGradient: ['rgba(109, 40, 217, 0.25)', 'rgba(124, 58, 237, 0.35)', 'rgba(167, 139, 250, 0.35)', 'rgba(99, 102, 241, 0.30)'],
    neonStops: ['#7c3aed', '#a78bfa', '#ede9fe', '#a78bfa', '#7c3aed'],
    svgStroke: '#a78bfa',
    svgFill: 'rgba(167, 139, 250, 0.20)',
    particleColor: '#ede9fe',
  },
  azure: {
    primary: '#38bdf8',
    secondary: '#0284c7',
    highlight: '#bae6fd',
    dim: 'rgba(56, 189, 248, 0.10)',
    glow: 'rgba(56, 189, 248, 0.40)',
    subtleGlow: 'rgba(56, 189, 248, 0.16)',
    waveGradient: ['rgba(2, 132, 199, 0.05)', 'rgba(56, 189, 248, 0.18)', 'rgba(186, 230, 253, 0.28)', 'rgba(56, 189, 248, 0.18)', 'rgba(2, 132, 199, 0.05)'],
    auroraGradient: ['rgba(2, 132, 199, 0.25)', 'rgba(59, 130, 246, 0.35)', 'rgba(96, 165, 250, 0.35)', 'rgba(14, 165, 233, 0.30)'],
    neonStops: ['#0284c7', '#38bdf8', '#bae6fd', '#38bdf8', '#0284c7'],
    svgStroke: '#38bdf8',
    svgFill: 'rgba(56, 189, 248, 0.20)',
    particleColor: '#bae6fd',
  },
  red: {
    primary: '#f87171',
    secondary: '#dc2626',
    highlight: '#fee2e2',
    dim: 'rgba(248, 113, 113, 0.10)',
    glow: 'rgba(248, 113, 113, 0.40)',
    subtleGlow: 'rgba(248, 113, 113, 0.16)',
    waveGradient: ['rgba(220, 38, 38, 0.05)', 'rgba(248, 113, 113, 0.18)', 'rgba(254, 226, 226, 0.28)', 'rgba(248, 113, 113, 0.18)', 'rgba(220, 38, 38, 0.05)'],
    auroraGradient: ['rgba(185, 28, 28, 0.25)', 'rgba(220, 38, 38, 0.35)', 'rgba(248, 113, 113, 0.35)', 'rgba(225, 29, 72, 0.30)'],
    neonStops: ['#dc2626', '#f87171', '#fee2e2', '#f87171', '#dc2626'],
    svgStroke: '#f87171',
    svgFill: 'rgba(248, 113, 113, 0.20)',
    particleColor: '#fee2e2',
  },
  amber: {
    primary: '#fbbf24',
    secondary: '#d97706',
    highlight: '#fef3c7',
    dim: 'rgba(251, 191, 36, 0.10)',
    glow: 'rgba(245, 158, 11, 0.40)',
    subtleGlow: 'rgba(245, 158, 11, 0.16)',
    waveGradient: ['rgba(217, 119, 6, 0.05)', 'rgba(251, 191, 36, 0.18)', 'rgba(254, 243, 199, 0.28)', 'rgba(251, 191, 36, 0.18)', 'rgba(217, 119, 6, 0.05)'],
    auroraGradient: ['rgba(180, 83, 9, 0.25)', 'rgba(217, 119, 6, 0.35)', 'rgba(251, 191, 36, 0.35)', 'rgba(245, 158, 11, 0.30)'],
    neonStops: ['#d97706', '#fbbf24', '#fef3c7', '#fbbf24', '#d97706'],
    svgStroke: '#fbbf24',
    svgFill: 'rgba(251, 191, 36, 0.20)',
    particleColor: '#fef3c7',
  },
  teal: {
    primary: '#2dd4bf',
    secondary: '#0d9488',
    highlight: '#ccfbf1',
    dim: 'rgba(45, 212, 191, 0.10)',
    glow: 'rgba(20, 184, 166, 0.40)',
    subtleGlow: 'rgba(20, 184, 166, 0.16)',
    waveGradient: ['rgba(13, 148, 136, 0.05)', 'rgba(45, 212, 191, 0.18)', 'rgba(204, 251, 241, 0.28)', 'rgba(45, 212, 191, 0.18)', 'rgba(13, 148, 136, 0.05)'],
    auroraGradient: ['rgba(15, 118, 110, 0.25)', 'rgba(13, 148, 136, 0.35)', 'rgba(45, 212, 191, 0.35)', 'rgba(6, 182, 212, 0.30)'],
    neonStops: ['#0d9488', '#2dd4bf', '#ccfbf1', '#2dd4bf', '#0d9488'],
    svgStroke: '#2dd4bf',
    svgFill: 'rgba(45, 212, 191, 0.20)',
    particleColor: '#ccfbf1',
  },
  rose: {
    primary: '#fb7185',
    secondary: '#e11d48',
    highlight: '#ffe4e6',
    dim: 'rgba(251, 113, 133, 0.10)',
    glow: 'rgba(244, 63, 94, 0.40)',
    subtleGlow: 'rgba(244, 63, 94, 0.16)',
    waveGradient: ['rgba(225, 29, 72, 0.05)', 'rgba(251, 113, 133, 0.18)', 'rgba(255, 228, 230, 0.28)', 'rgba(251, 113, 133, 0.18)', 'rgba(225, 29, 72, 0.05)'],
    auroraGradient: ['rgba(190, 18, 60, 0.25)', 'rgba(225, 29, 72, 0.35)', 'rgba(251, 113, 133, 0.35)', 'rgba(244, 63, 94, 0.30)'],
    neonStops: ['#e11d48', '#fb7185', '#ffe4e6', '#fb7185', '#e11d48'],
    svgStroke: '#fb7185',
    svgFill: 'rgba(251, 113, 133, 0.20)',
    particleColor: '#ffe4e6',
  },
  emerald: {
    primary: '#34d399',
    secondary: '#059669',
    highlight: '#a7f3d0',
    dim: 'rgba(52, 211, 153, 0.10)',
    glow: 'rgba(52, 211, 153, 0.40)',
    subtleGlow: 'rgba(52, 211, 153, 0.16)',
    waveGradient: ['rgba(5, 150, 105, 0.05)', 'rgba(52, 211, 153, 0.18)', 'rgba(167, 243, 208, 0.28)', 'rgba(52, 211, 153, 0.18)', 'rgba(5, 150, 105, 0.05)'],
    auroraGradient: ['rgba(5, 150, 105, 0.25)', 'rgba(16, 185, 129, 0.35)', 'rgba(45, 212, 191, 0.35)', 'rgba(13, 148, 136, 0.30)'],
    neonStops: ['#059669', '#34d399', '#a7f3d0', '#34d399', '#059669'],
    svgStroke: '#34d399',
    svgFill: 'rgba(52, 211, 153, 0.20)',
    particleColor: '#a7f3d0',
  },
  pastel_mint: {
    primary: '#5eead4',
    secondary: '#0f766e',
    highlight: '#99f6e4',
    dim: 'rgba(94, 234, 212, 0.12)',
    glow: 'rgba(94, 234, 212, 0.35)',
    subtleGlow: 'rgba(94, 234, 212, 0.14)',
    waveGradient: ['rgba(15, 118, 110, 0.05)', 'rgba(94, 234, 212, 0.16)', 'rgba(153, 246, 228, 0.24)', 'rgba(94, 234, 212, 0.16)', 'rgba(15, 118, 110, 0.05)'],
    auroraGradient: ['rgba(15, 118, 110, 0.20)', 'rgba(45, 212, 191, 0.25)', 'rgba(94, 234, 212, 0.25)', 'rgba(153, 246, 228, 0.22)'],
    neonStops: ['#0f766e', '#2dd4bf', '#99f6e4', '#2dd4bf', '#0f766e'],
    svgStroke: '#5eead4',
    svgFill: 'rgba(94, 234, 212, 0.18)',
    particleColor: '#99f6e4',
  },
  pastel_lavender: {
    primary: '#c4b5db',
    secondary: '#5b4b70',
    highlight: '#e2d9ee',
    dim: 'rgba(196, 181, 219, 0.12)',
    glow: 'rgba(196, 181, 219, 0.30)',
    subtleGlow: 'rgba(196, 181, 219, 0.14)',
    waveGradient: ['rgba(91, 75, 112, 0.05)', 'rgba(196, 181, 219, 0.16)', 'rgba(226, 217, 238, 0.24)', 'rgba(196, 181, 219, 0.16)', 'rgba(91, 75, 112, 0.05)'],
    auroraGradient: ['rgba(91, 75, 112, 0.20)', 'rgba(169, 154, 194, 0.25)', 'rgba(196, 181, 219, 0.25)', 'rgba(226, 217, 238, 0.20)'],
    neonStops: ['#5b4b70', '#a99ac2', '#e2d9ee', '#a99ac2', '#5b4b70'],
    svgStroke: '#c4b5db',
    svgFill: 'rgba(196, 181, 219, 0.16)',
    particleColor: '#e2d9ee',
  },
  pastel_peach: {
    primary: '#ebba9e',
    secondary: '#7d4e38',
    highlight: '#f5d5c3',
    dim: 'rgba(235, 186, 158, 0.12)',
    glow: 'rgba(235, 186, 158, 0.30)',
    subtleGlow: 'rgba(235, 186, 158, 0.14)',
    waveGradient: ['rgba(125, 78, 56, 0.05)', 'rgba(235, 186, 158, 0.16)', 'rgba(245, 213, 195, 0.24)', 'rgba(235, 186, 158, 0.16)', 'rgba(125, 78, 56, 0.05)'],
    auroraGradient: ['rgba(125, 78, 56, 0.20)', 'rgba(217, 156, 123, 0.25)', 'rgba(235, 186, 158, 0.25)', 'rgba(245, 213, 195, 0.20)'],
    neonStops: ['#7d4e38', '#d99c7b', '#f5d5c3', '#d99c7b', '#7d4e38'],
    svgStroke: '#ebba9e',
    svgFill: 'rgba(235, 186, 158, 0.16)',
    particleColor: '#f5d5c3',
  },
  pastel_rose: {
    primary: '#e2afc3',
    secondary: '#704859',
    highlight: '#f2d3df',
    dim: 'rgba(226, 175, 195, 0.12)',
    glow: 'rgba(226, 175, 195, 0.30)',
    subtleGlow: 'rgba(226, 175, 195, 0.14)',
    waveGradient: ['rgba(112, 72, 89, 0.05)', 'rgba(226, 175, 195, 0.16)', 'rgba(242, 211, 223, 0.24)', 'rgba(226, 175, 195, 0.16)', 'rgba(112, 72, 89, 0.05)'],
    auroraGradient: ['rgba(112, 72, 89, 0.20)', 'rgba(204, 162, 181, 0.25)', 'rgba(226, 175, 195, 0.25)', 'rgba(242, 211, 223, 0.20)'],
    neonStops: ['#704859', '#cca2b5', '#f2d3df', '#cca2b5', '#704859'],
    svgStroke: '#e2afc3',
    svgFill: 'rgba(226, 175, 195, 0.16)',
    particleColor: '#f2d3df',
  },
  pastel_sky: {
    primary: '#a5c6de',
    secondary: '#3d5a73',
    highlight: '#cde0ee',
    dim: 'rgba(165, 198, 222, 0.12)',
    glow: 'rgba(165, 198, 222, 0.30)',
    subtleGlow: 'rgba(165, 198, 222, 0.14)',
    waveGradient: ['rgba(61, 90, 115, 0.05)', 'rgba(165, 198, 222, 0.16)', 'rgba(205, 224, 238, 0.24)', 'rgba(165, 198, 222, 0.16)', 'rgba(61, 90, 115, 0.05)'],
    auroraGradient: ['rgba(61, 90, 115, 0.20)', 'rgba(142, 174, 200, 0.25)', 'rgba(165, 198, 222, 0.25)', 'rgba(205, 224, 238, 0.20)'],
    neonStops: ['#3d5a73', '#8eaec8', '#cde0ee', '#8eaec8', '#3d5a73'],
    svgStroke: '#a5c6de',
    svgFill: 'rgba(165, 198, 222, 0.16)',
    particleColor: '#cde0ee',
  },
  pastel_vanilla: {
    primary: '#e8d49d',
    secondary: '#6d5a37',
    highlight: '#f4e6be',
    dim: 'rgba(232, 212, 157, 0.12)',
    glow: 'rgba(232, 212, 157, 0.30)',
    subtleGlow: 'rgba(232, 212, 157, 0.14)',
    waveGradient: ['rgba(109, 90, 55, 0.05)', 'rgba(232, 212, 157, 0.16)', 'rgba(244, 230, 190, 0.24)', 'rgba(232, 212, 157, 0.16)', 'rgba(109, 90, 55, 0.05)'],
    auroraGradient: ['rgba(109, 90, 55, 0.20)', 'rgba(214, 190, 127, 0.25)', 'rgba(232, 212, 157, 0.25)', 'rgba(244, 230, 190, 0.20)'],
    neonStops: ['#6d5a37', '#d6be7f', '#f4e6be', '#d6be7f', '#6d5a37'],
    svgStroke: '#e8d49d',
    svgFill: 'rgba(232, 212, 157, 0.16)',
    particleColor: '#f4e6be',
  },
  pastel_sage: {
    primary: '#a8cbb3',
    secondary: '#405d4b',
    highlight: '#cee3d5',
    dim: 'rgba(168, 203, 179, 0.12)',
    glow: 'rgba(168, 203, 179, 0.30)',
    subtleGlow: 'rgba(168, 203, 179, 0.14)',
    waveGradient: ['rgba(64, 93, 75, 0.05)', 'rgba(168, 203, 179, 0.16)', 'rgba(206, 227, 213, 0.24)', 'rgba(168, 203, 179, 0.16)', 'rgba(64, 93, 75, 0.05)'],
    auroraGradient: ['rgba(64, 93, 75, 0.20)', 'rgba(145, 181, 157, 0.25)', 'rgba(168, 203, 179, 0.25)', 'rgba(206, 227, 213, 0.20)'],
    neonStops: ['#405d4b', '#91b59d', '#cee3d5', '#91b59d', '#405d4b'],
    svgStroke: '#a8cbb3',
    svgFill: 'rgba(168, 203, 179, 0.16)',
    particleColor: '#cee3d5',
  },
  pastel_sand: {
    primary: '#e6ccb2',
    secondary: '#78583c',
    highlight: '#fbf8f5',
    dim: 'rgba(230, 204, 178, 0.12)',
    glow: 'rgba(230, 204, 178, 0.30)',
    subtleGlow: 'rgba(230, 204, 178, 0.14)',
    waveGradient: ['rgba(120, 88, 60, 0.05)', 'rgba(230, 204, 178, 0.16)', 'rgba(251, 248, 245, 0.24)', 'rgba(230, 204, 178, 0.16)', 'rgba(120, 88, 60, 0.05)'],
    auroraGradient: ['rgba(120, 88, 60, 0.20)', 'rgba(212, 185, 150, 0.25)', 'rgba(230, 204, 178, 0.25)', 'rgba(237, 224, 212, 0.20)'],
    neonStops: ['#78583c', '#d4b996', '#fbf8f5', '#d4b996', '#78583c'],
    svgStroke: '#e6ccb2',
    svgFill: 'rgba(230, 204, 178, 0.16)',
    particleColor: '#fbf8f5',
  },
};

// Default signature palettes for standalone (non-adaptive) mode
export const DEFAULT_ANIMATION_PALETTES: Record<PanelAnimation, ThemeAnimationPalette> = {
  shimmer: THEME_ANIMATION_PALETTES.gray,
  pulse: THEME_ANIMATION_PALETTES.cyan,
  breath: THEME_ANIMATION_PALETTES.azure,
  wave: THEME_ANIMATION_PALETTES.azure,
  aurora: {
    ...THEME_ANIMATION_PALETTES.cyan,
    auroraGradient: ['rgba(16, 185, 129, 0.30)', 'rgba(6, 182, 212, 0.35)', 'rgba(168, 85, 247, 0.35)', 'rgba(236, 72, 153, 0.30)'],
  },
  neon: {
    ...THEME_ANIMATION_PALETTES.cyan,
    neonStops: ['#38bdf8', '#818cf8', '#c084fc', '#f472b6', '#38bdf8'],
  },
  shapes_bubbles: {
    ...THEME_ANIMATION_PALETTES.azure,
    svgStroke: '#38bdf8',
    svgFill: 'rgba(56, 189, 248, 0.25)',
    particleColor: '#bae6fd',
  },
  shapes_ocean: {
    ...THEME_ANIMATION_PALETTES.cyan,
    svgStroke: '#06b6d4',
    svgFill: 'rgba(8, 145, 178, 0.30)',
    particleColor: '#67e8f9',
  },
  shapes_geometry: {
    ...THEME_ANIMATION_PALETTES.purple,
    svgStroke: '#a855f7',
    svgFill: 'rgba(168, 85, 247, 0.20)',
    particleColor: '#e9d5ff',
  },
  shapes_techno: {
    ...THEME_ANIMATION_PALETTES.lime,
    svgStroke: '#84cc16',
    svgFill: 'rgba(132, 204, 22, 0.25)',
    particleColor: '#bef264',
  },
  shapes_cyber: {
    ...THEME_ANIMATION_PALETTES.purple,
    svgStroke: '#ec4899',
    svgFill: 'rgba(236, 72, 153, 0.25)',
    particleColor: '#38bdf8',
  },
  shapes_nature: {
    ...THEME_ANIMATION_PALETTES.emerald,
    svgStroke: '#10b981',
    svgFill: 'rgba(16, 185, 129, 0.25)',
    particleColor: '#fbbf24',
  },
  shapes_space: {
    ...THEME_ANIMATION_PALETTES.purple,
    svgStroke: '#818cf8',
    svgFill: 'rgba(99, 102, 241, 0.25)',
    particleColor: '#ffffff',
  },
  none: THEME_ANIMATION_PALETTES.gray,
};

export interface PanelAnimationOption {
  id: PanelAnimation;
  labelKey: string;
  descKey: string;
  badge?: string;
  iconName: string;
}

export interface PanelAnimationCategoryGroup {
  id: string;
  titleKey: string;
  icon: string;
  items: PanelAnimationOption[];
}

export const PANEL_ANIMATION_GROUPS: PanelAnimationCategoryGroup[] = [
  {
    id: 'lightEffects',
    titleKey: 'settings.panelAnimationGroup.lightEffects',
    icon: 'sparkles',
    items: [
      {
        id: 'shimmer',
        labelKey: 'settings.panelAnimation.shimmer',
        descKey: 'settings.panelAnimation.shimmerDesc',
        iconName: 'shimmer',
      },
      {
        id: 'pulse',
        labelKey: 'settings.panelAnimation.pulse',
        descKey: 'settings.panelAnimation.pulseDesc',
        iconName: 'pulse',
      },
      {
        id: 'breath',
        labelKey: 'settings.panelAnimation.breath',
        descKey: 'settings.panelAnimation.breathDesc',
        iconName: 'breath',
      },
      {
        id: 'wave',
        labelKey: 'settings.panelAnimation.wave',
        descKey: 'settings.panelAnimation.waveDesc',
        iconName: 'wave',
      },
      {
        id: 'aurora',
        labelKey: 'settings.panelAnimation.aurora',
        descKey: 'settings.panelAnimation.auroraDesc',
        iconName: 'aurora',
      },
      {
        id: 'neon',
        labelKey: 'settings.panelAnimation.neon',
        descKey: 'settings.panelAnimation.neonDesc',
        iconName: 'neon',
      },
      {
        id: 'none',
        labelKey: 'settings.panelAnimation.none',
        descKey: 'settings.panelAnimation.noneDesc',
        iconName: 'none',
      },
    ],
  },
  {
    id: 'vectorShapes',
    titleKey: 'settings.panelAnimationGroup.vectorShapes',
    icon: 'shapes',
    items: [
      {
        id: 'shapes_bubbles',
        labelKey: 'settings.panelAnimation.shapes_bubbles',
        descKey: 'settings.panelAnimation.shapes_bubblesDesc',
        iconName: 'bubbles',
      },
      {
        id: 'shapes_ocean',
        labelKey: 'settings.panelAnimation.shapes_ocean',
        descKey: 'settings.panelAnimation.shapes_oceanDesc',
        iconName: 'ocean',
      },
      {
        id: 'shapes_geometry',
        labelKey: 'settings.panelAnimation.shapes_geometry',
        descKey: 'settings.panelAnimation.shapes_geometryDesc',
        iconName: 'geometry',
      },
      {
        id: 'shapes_techno',
        labelKey: 'settings.panelAnimation.shapes_techno',
        descKey: 'settings.panelAnimation.shapes_technoDesc',
        iconName: 'techno',
      },
      {
        id: 'shapes_cyber',
        labelKey: 'settings.panelAnimation.shapes_cyber',
        descKey: 'settings.panelAnimation.shapes_cyberDesc',
        iconName: 'cyber',
      },
      {
        id: 'shapes_nature',
        labelKey: 'settings.panelAnimation.shapes_nature',
        descKey: 'settings.panelAnimation.shapes_natureDesc',
        iconName: 'nature',
      },
      {
        id: 'shapes_space',
        labelKey: 'settings.panelAnimation.shapes_space',
        descKey: 'settings.panelAnimation.shapes_spaceDesc',
        iconName: 'space',
      },
    ],
  },
];

export const getEffectivePalette = (
  anim: PanelAnimation,
  theme: Theme,
  isAdaptive: boolean
): ThemeAnimationPalette => {
  if (isAdaptive) {
    return THEME_ANIMATION_PALETTES[theme] || THEME_ANIMATION_PALETTES.cyan;
  }
  return DEFAULT_ANIMATION_PALETTES[anim] || THEME_ANIMATION_PALETTES.cyan;
};

export interface BubbleAnimationConfig {
  count: number;          // Bubble density / count (4 - 40, default: 14)
  baseSize: number;       // Base bubble radius (15 - 90 px, default: 40)
  sizeVariance: number;   // Random size variance % (0 - 100%, default: 50%)
  baseSpeed: number;      // Base upward speed (6 - 60 px/s, default: 24)
  speedVariance: number;  // Speed variance % (0 - 100%, default: 45%)
  opacity: number;        // Opacity / Glow intensity (0.1 - 1.0, default: 0.65)
  wobbleAmp: number;      // Horizontal wave wobble amplitude (0 - 25 px, default: 10)
}

export interface CyberGridAnimationConfig {
  count: number;          // Photon tracer density / count (2 - 30, default: 9)
  gridWidth: number;      // Matrix cell width (16 - 80 px, default: 36)
  gridHeight: number;     // Matrix cell height (8 - 40 px, default: 14)
  baseSize: number;       // Tracer head radius (1.0 - 5.0 px, default: 2.2)
  sizeVariance: number;   // Size variance % (0 - 100%, default: 40%)
  baseSpeed: number;      // Base tracer speed (40 - 360 px/s, default: 160)
  speedVariance: number;  // Speed variance % (0 - 100%, default: 40%)
  tailLength: number;     // Laser trail length (20 - 300 px, default: 120)
  tailOpacity: number;    // Trail opacity / brightness (0.1 - 1.0, default: 0.85)
  allowTurns: boolean;    // Allow tracers to turn 90° at grid intersections (default: true)
  turnChance: number;     // Probability to turn at junction % (5 - 95%, default: 35%)
}

export interface PanelAnimationConfig {
  shapes_bubbles: BubbleAnimationConfig;
  shapes_cyber: CyberGridAnimationConfig;
}

export const DEFAULT_BUBBLE_CONFIG: BubbleAnimationConfig = {
  count: 14,
  baseSize: 40,
  sizeVariance: 50,
  baseSpeed: 24,
  speedVariance: 45,
  opacity: 0.65,
  wobbleAmp: 10,
};

export const DEFAULT_CYBER_CONFIG: CyberGridAnimationConfig = {
  count: 9,
  gridWidth: 36,
  gridHeight: 14,
  baseSize: 2.2,
  sizeVariance: 40,
  baseSpeed: 160,
  speedVariance: 40,
  tailLength: 120,
  tailOpacity: 0.85,
  allowTurns: true,
  turnChance: 35,
};

export const DEFAULT_PANEL_ANIMATION_CONFIG: PanelAnimationConfig = {
  shapes_bubbles: DEFAULT_BUBBLE_CONFIG,
  shapes_cyber: DEFAULT_CYBER_CONFIG,
};

export const isConfigurableAnimation = (
  anim: string
): anim is keyof PanelAnimationConfig => {
  return anim === 'shapes_bubbles' || anim === 'shapes_cyber';
};
```

## components/settings/appearance/connectionAnimationDefinitions.ts

```typescript
import { ConnectionAnimationStyle, ConnectionColorMode, ConnectionAnimationConfig, Theme } from '../../../types';

export interface ConnectionThemeOption {
  id: ConnectionAnimationStyle;
  titleKey: string;
  descKey: string;
  badgeKey: string;
  accentColor: string;
  glowColor: string;
  iconName: string;
  previewType: 'trail' | 'neon' | 'pulse' | 'shimmer' | 'particles' | 'beam' | 'classic';
  isWholeLine?: boolean; // True for animations where the entire line glows/pulses rather than moving dashes
}

export const CONNECTION_THEMES: ConnectionThemeOption[] = [
  {
    id: 'cyber_tron',
    titleKey: 'settings.connectionTheme.cyber_tron',
    descKey: 'settings.connectionTheme.cyber_tronDesc',
    badgeKey: 'settings.connectionTheme.cyber_tronBadge',
    accentColor: '#00f0ff',
    glowColor: 'rgba(0, 240, 255, 0.85)',
    iconName: 'tron',
    previewType: 'trail',
    isWholeLine: false,
  },
  {
    id: 'neon_flow',
    titleKey: 'settings.connectionTheme.neon_flow',
    descKey: 'settings.connectionTheme.neon_flowDesc',
    badgeKey: 'settings.connectionTheme.neon_flowBadge',
    accentColor: '#ec4899',
    glowColor: 'rgba(236, 72, 153, 0.85)',
    iconName: 'neon',
    previewType: 'neon',
    isWholeLine: true,
  },
  {
    id: 'pulse',
    titleKey: 'settings.connectionTheme.pulse',
    descKey: 'settings.connectionTheme.pulseDesc',
    badgeKey: 'settings.connectionTheme.pulseBadge',
    accentColor: '#38bdf8',
    glowColor: 'rgba(56, 189, 248, 0.85)',
    iconName: 'pulse',
    previewType: 'pulse',
    isWholeLine: true,
  },
  {
    id: 'shimmer',
    titleKey: 'settings.connectionTheme.shimmer',
    descKey: 'settings.connectionTheme.shimmerDesc',
    badgeKey: 'settings.connectionTheme.shimmerBadge',
    accentColor: '#fef08a',
    glowColor: 'rgba(254, 240, 138, 0.85)',
    iconName: 'shimmer',
    previewType: 'shimmer',
    isWholeLine: true,
  },
  {
    id: 'particle_stream',
    titleKey: 'settings.connectionTheme.particle_stream',
    descKey: 'settings.connectionTheme.particle_streamDesc',
    badgeKey: 'settings.connectionTheme.particle_streamBadge',
    accentColor: '#34d399',
    glowColor: 'rgba(52, 211, 153, 0.85)',
    iconName: 'particles',
    previewType: 'particles',
    isWholeLine: false,
  },
  {
    id: 'energy_beam',
    titleKey: 'settings.connectionTheme.energy_beam',
    descKey: 'settings.connectionTheme.energy_beamDesc',
    badgeKey: 'settings.connectionTheme.energy_beamBadge',
    accentColor: '#a855f7',
    glowColor: 'rgba(168, 85, 247, 0.85)',
    iconName: 'beam',
    previewType: 'beam',
    isWholeLine: false,
  },
  {
    id: 'classic',
    titleKey: 'settings.connectionTheme.classic',
    descKey: 'settings.connectionTheme.classicDesc',
    badgeKey: 'settings.connectionTheme.classicBadge',
    accentColor: '#9ca3af',
    glowColor: 'rgba(156, 163, 175, 0.5)',
    iconName: 'classic',
    previewType: 'classic',
    isWholeLine: false,
  },
];

export interface ColorModeOption {
  id: ConnectionColorMode;
  titleKey: string;
  previewColor: string;
}

export const CONNECTION_COLOR_MODES: ColorModeOption[] = [
  {
    id: 'handle_type',
    titleKey: 'settings.connectionColor.handle_type',
    previewColor: 'linear-gradient(135deg, #22d3ee 0%, #ec4899 50%, #3b82f6 100%)',
  },
  {
    id: 'theme',
    titleKey: 'settings.connectionColor.theme',
    previewColor: 'var(--color-accent, #0891b2)',
  },
  {
    id: 'cyber_cyan',
    titleKey: 'settings.connectionColor.cyber_cyan',
    previewColor: '#00f0ff',
  },
  {
    id: 'neon_amber',
    titleKey: 'settings.connectionColor.neon_amber',
    previewColor: '#ffb700',
  },
  {
    id: 'plasma_pink',
    titleKey: 'settings.connectionColor.plasma_pink',
    previewColor: '#ff007f',
  },
  {
    id: 'matrix_green',
    titleKey: 'settings.connectionColor.matrix_green',
    previewColor: '#00ff66',
  },
  {
    id: 'rainbow',
    titleKey: 'settings.connectionColor.rainbow',
    previewColor: 'linear-gradient(90deg, #ff0055, #ffaa00, #00ff66, #00f0ff, #a855f7)',
  },
];

export const getEffectiveConnectionColor = (
  colorMode: ConnectionColorMode,
  defaultHandleColor: string,
  themeColor: string
): string => {
  switch (colorMode) {
    case 'handle_type':
      return defaultHandleColor;
    case 'theme':
      return themeColor || '#22d3ee';
    case 'cyber_cyan':
      return '#00f0ff';
    case 'neon_amber':
      return '#ffb700';
    case 'plasma_pink':
      return '#ff007f';
    case 'matrix_green':
      return '#00ff66';
    case 'rainbow':
      return '#00f0ff';
    default:
      return defaultHandleColor;
  }
};

/**
 * Returns color palette array for continuous shifting gradient in Neon Flow
 */
export const getNeonFlowGradientStops = (
  colorMode: ConnectionColorMode,
  baseColor: string
): string[] => {
  switch (colorMode) {
    case 'cyber_cyan':
      return ['#00f0ff', '#0077ff', '#7000ff', '#00f0ff', '#38bdf8'];
    case 'neon_amber':
      return ['#ffb700', '#ff5500', '#ff0055', '#ffaa00', '#ffcc00'];
    case 'plasma_pink':
      return ['#ff007f', '#a855f7', '#00f0ff', '#ec4899', '#ff007f'];
    case 'matrix_green':
      return ['#00ff66', '#00f0ff', '#a3e635', '#059669', '#00ff66'];
    case 'rainbow':
      return ['#ff0055', '#ffaa00', '#00ff66', '#00f0ff', '#a855f7', '#ff0055'];
    case 'theme':
    case 'handle_type':
    default:
      return [baseColor, '#a855f7', '#ec4899', '#38bdf8', baseColor];
  }
};

/**
 * 9 Gradations for Cyber Tron tail fading (plus 1 photon head = 10 stages total)
 */
export const CYBER_TRON_GRADATIONS = [
  // level 0: Tail tip (full length, lowest opacity, soft glow)
  { lenFrac: 1.00, widthMul: 0.40, opacityMul: 0.08 },
  // level 1
  { lenFrac: 0.88, widthMul: 0.48, opacityMul: 0.16 },
  // level 2
  { lenFrac: 0.76, widthMul: 0.56, opacityMul: 0.25 },
  // level 3
  { lenFrac: 0.64, widthMul: 0.64, opacityMul: 0.36 },
  // level 4
  { lenFrac: 0.52, widthMul: 0.72, opacityMul: 0.48 },
  // level 5
  { lenFrac: 0.40, widthMul: 0.80, opacityMul: 0.60 },
  // level 6
  { lenFrac: 0.30, widthMul: 0.88, opacityMul: 0.72 },
  // level 7
  { lenFrac: 0.20, widthMul: 0.98, opacityMul: 0.84 },
  // level 8: Just behind the photon head
  { lenFrac: 0.10, widthMul: 1.10, opacityMul: 0.94 },
];
```

## services/processors/types.ts

```typescript

import { Node, NodeType } from '../../types';

export interface ProcessingContext {
  node: Node;
  upstreamData: (string | { base64ImageData: string, mimeType: string })[];
  // Callbacks for side effects
  saveImageToCache: (frameNumber: number, dataUrl: string) => void;
}

export interface ProcessResult {
  value: string | { [key: string]: any } | null;
  downloadData?: { url: string; prompt: string; type: NodeType };
}

export type NodeProcessor = (context: ProcessingContext) => Promise<ProcessResult>;
```

## services/processors/index.ts

```typescript

import { NodeType } from '../../types';
import { NodeProcessor } from './types';
import { 
    processPromptProcessor, 
    processPromptSanitizer, 
    processVideoPromptProcessor, 
    processTranslator 
} from './textProcessors';
import { processImageOutput } from './imageProcessors';
import { 
    processPromptAnalyzer, 
    processCharacterAnalyzer, 
    processImageAnalyzer 
} from './analysisProcessors';
import { 
    processScriptGenerator, 
    processCharacterGenerator, 
    processPromptSequenceEditor 
} from './generationProcessors';

export { processImageEditor } from './imageProcessors';
export type { NodeProcessor, ProcessingContext, ProcessResult } from './types';

export const processorRegistry: Record<string, NodeProcessor> = {
    [NodeType.PROMPT_PROCESSOR]: processPromptProcessor,
    [NodeType.PROMPT_SANITIZER]: processPromptSanitizer,
    [NodeType.VIDEO_PROMPT_PROCESSOR]: processVideoPromptProcessor,
    [NodeType.TRANSLATOR]: processTranslator,
    [NodeType.IMAGE_OUTPUT]: processImageOutput,
    [NodeType.PROMPT_ANALYZER]: processPromptAnalyzer,
    [NodeType.CHARACTER_ANALYZER]: processCharacterAnalyzer,
    [NodeType.IMAGE_ANALYZER]: processImageAnalyzer,
    [NodeType.SCRIPT_GENERATOR]: processScriptGenerator,
    [NodeType.CHARACTER_GENERATOR]: processCharacterGenerator,
    [NodeType.PROMPT_SEQUENCE_EDITOR]: processPromptSequenceEditor,
};

export const getProcessor = (type: NodeType): NodeProcessor | undefined => {
    return processorRegistry[type];
};
```

## services/modelConfig.ts

```typescript
import { useState, useEffect } from 'react';
import { 
    isOpenAiEnabled, 
    setOpenAiEnabled, 
    getOpenAiApiKey, 
    setOpenAiApiKey, 
    OPENAI_CONFIG_CHANGE_EVENT, 
    notifyOpenAiConfigChanged 
} from './openaiService';
import {
    isTripoEnabled,
    setTripoEnabled,
    getTripoApiKey,
    setTripoApiKey,
    getTripoModelVersion,
    setTripoModelVersion,
    TRIPO_CONFIG_CHANGE_EVENT,
    notifyTripoConfigChanged,
    useTripoEnabled
} from './tripoService';

export { 
    isOpenAiEnabled, 
    setOpenAiEnabled, 
    getOpenAiApiKey, 
    setOpenAiApiKey, 
    OPENAI_CONFIG_CHANGE_EVENT, 
    notifyOpenAiConfigChanged,
    isTripoEnabled,
    setTripoEnabled,
    getTripoApiKey,
    setTripoApiKey,
    getTripoModelVersion,
    setTripoModelVersion,
    TRIPO_CONFIG_CHANGE_EVENT,
    notifyTripoConfigChanged,
    useTripoEnabled
};

export type LLMMode = 'flash' | 'pro';

export interface ModelOption {
    id: string;
    name: string;
    description: string;
    tier: LLMMode;
}

export interface ImageModelOption {
    value: string;
    label: string;
    provider: 'google' | 'openai';
    description?: string;
}

export const GOOGLE_IMAGE_MODELS: ImageModelOption[] = [
    { value: 'imagen-4.0-generate-001', label: 'Imagen 4.0 (Quality)', provider: 'google' },
    { value: 'imagen-4.0-ultra-generate-preview-06-06', label: 'Imagen 4.0 Ultra (Preview)', provider: 'google' },
    { value: 'imagen-3.0-generate-002', label: 'Imagen 3.0', provider: 'google' },
    { value: 'gemini-3-pro-image-preview', label: 'Gemini 3.0 Pro Image (Nano Banana Pro)', provider: 'google' },
    { value: 'gemini-3.1-flash-image', label: 'Gemini 3.1 Flash Image (Nano Banana 2)', provider: 'google' },
    { value: 'gemini-3.1-flash-image-preview', label: 'Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)', provider: 'google' },
    { value: 'gemini-2.5-flash-image', label: 'Gemini 2.5 Flash Image (Nano Banana)', provider: 'google' }
];

export const OPENAI_IMAGE_MODELS: ImageModelOption[] = [
    { value: 'gpt-image-2.5-flare', label: 'GPT-Image-2.5 Flare (Fast / Primary)', provider: 'openai', description: 'Fast, primary next-generation OpenAI image model' },
    { value: 'gpt-image-2.5-sunburst', label: 'GPT-Image-2.5 Sunburst (High Precision / Edits)', provider: 'openai', description: 'High precision, production-grade OpenAI model for complex edits' },
    { value: 'gpt-image-2', label: 'GPT-Image-2 (OpenAI)', provider: 'openai', description: 'Next-generation OpenAI image model with custom resolution & quality' },
    { value: 'dall-e-3', label: 'DALL·E 3 (OpenAI - Natural/HD)', provider: 'openai', description: 'Latest OpenAI high quality image generation model' },
    { value: 'dall-e-3-vivid', label: 'DALL·E 3 Vivid (OpenAI - Hyperrealistic)', provider: 'openai', description: 'Vivid, dramatic aesthetic' },
    { value: 'dall-e-2', label: 'DALL·E 2 (OpenAI - Fast)', provider: 'openai', description: 'Fast standard model' }
];

export const IMAGE_EDITOR_GOOGLE_MODELS: ImageModelOption[] = [
    { value: 'gemini-3-pro-image-preview', label: 'Gemini 3.0 Pro Image (Nano Banana Pro)', provider: 'google', description: 'Advanced image editing, inpainting & multi-input composition' },
    { value: 'gemini-3.1-flash-image', label: 'Gemini 3.1 Flash Image (Nano Banana 2)', provider: 'google', description: 'High-speed multimodal image editing & transformations' },
    { value: 'gemini-3.1-flash-image-preview', label: 'Gemini 3.1 Flash Image Preview (Nano Banana 2 Lite)', provider: 'google', description: 'Lightweight preview editing model' },
    { value: 'gemini-2.5-flash-image', label: 'Gemini 2.5 Flash Image (Nano Banana)', provider: 'google', description: 'Fast standard multimodal image editing' }
];

export const IMAGE_EDITOR_OPENAI_MODELS: ImageModelOption[] = [
    { value: 'gpt-image-2.5-flare', label: 'GPT-Image-2.5 Flare (Fast / Primary)', provider: 'openai', description: 'Fast primary image editing model' },
    { value: 'gpt-image-2.5-sunburst', label: 'GPT-Image-2.5 Sunburst (High Precision / Edits)', provider: 'openai', description: 'High precision production editing & inpainting' },
    { value: 'gpt-image-2', label: 'GPT-Image-2 (OpenAI)', provider: 'openai', description: 'Next-generation OpenAI image model with custom resolution & quality' }
];

export const isOpenAiImageModel = (model?: string): boolean => {
    if (!model) return false;
    return model.startsWith('gpt-image') || model.startsWith('dall-e') || model.startsWith('openai') || model.includes('gpt-image');
};

export const isGptImage2Model = (model?: string): boolean => {
    if (!model) return false;
    return model.startsWith('gpt-image') || model.includes('gpt-image');
};

export const getImageModelOptions = (includeOpenAi: boolean = isOpenAiEnabled()): ImageModelOption[] => {
    if (includeOpenAi) {
        return [...GOOGLE_IMAGE_MODELS, ...OPENAI_IMAGE_MODELS];
    }
    return GOOGLE_IMAGE_MODELS;
};

export const getImageEditorModelOptions = (includeOpenAi: boolean = isOpenAiEnabled()): ImageModelOption[] => {
    // Specifically ignore legacy Imagen and DALL-E models for Image Editor as requested
    const googleModels = IMAGE_EDITOR_GOOGLE_MODELS.filter(m => !m.value.startsWith('imagen-') && !m.value.startsWith('dall-e'));
    if (includeOpenAi) {
        const openAiModels = IMAGE_EDITOR_OPENAI_MODELS.filter(m => !m.value.startsWith('imagen-') && !m.value.startsWith('dall-e'));
        return [...googleModels, ...openAiModels];
    }
    return googleModels;
};

export const isImageEditorModel = (modelId?: string): boolean => {
    if (!modelId) return false;
    const all = getImageEditorModelOptions(true);
    return all.some(m => m.value === modelId);
};

/**
 * React hook to subscribe to OpenAI toggle updates in real-time
 */
export const useOpenAiEnabled = (): boolean => {
    const [enabled, setEnabled] = useState<boolean>(() => isOpenAiEnabled());

    useEffect(() => {
        const handleUpdate = () => {
            setEnabled(isOpenAiEnabled());
        };

        window.addEventListener(OPENAI_CONFIG_CHANGE_EVENT, handleUpdate);
        window.addEventListener('storage', handleUpdate);

        return () => {
            window.removeEventListener(OPENAI_CONFIG_CHANGE_EVENT, handleUpdate);
            window.removeEventListener('storage', handleUpdate);
        };
    }, []);

    return enabled;
};


// Built-in pool of Flash and Pro models that can easily be extended as Google releases new versions
export const DEFAULT_FLASH_MODELS: ModelOption[] = [
    { id: 'gemini-3.7-flash', name: 'Gemini 3.7 Flash', description: 'Next-gen hybrid reasoning & high-speed model', tier: 'flash' },
    { id: 'gemini-3.6-flash', name: 'Gemini 3.6 Flash', description: 'Ultra-fast & intelligent Flash model (Default)', tier: 'flash' },
    { id: 'gemini-3.5-flash', name: 'Gemini 3.5 Flash', description: 'Advanced Flash model with enhanced multimodal performance', tier: 'flash' },
    { id: 'gemini-3.5-flash-lite', name: 'Gemini 3.5 Flash Lite', description: 'Ultra lightweight, cost-efficient, and fast', tier: 'flash' },
    { id: 'gemini-3-flash-preview', name: 'Gemini 3.0 Flash Preview', description: 'Fast multimodal reasoning model', tier: 'flash' },
    { id: 'gemini-2.5-flash', name: 'Gemini 2.5 Flash', description: 'Balanced speed, cost, and multimodal capabilities', tier: 'flash' },
    { id: 'gemini-2.0-flash', name: 'Gemini 2.0 Flash', description: 'High-speed production model', tier: 'flash' },
    { id: 'gemini-2.0-flash-lite', name: 'Gemini 2.0 Flash Lite', description: 'Cost-effective high throughput model', tier: 'flash' },
    { id: 'gemini-1.5-flash', name: 'Gemini 1.5 Flash', description: 'High throughput, low latency', tier: 'flash' },
];

export const DEFAULT_PRO_MODELS: ModelOption[] = [
    { id: 'gemini-3.1-pro-preview', name: 'Gemini 3.1 Pro Preview', description: 'Highest intelligence & complex reasoning (Default)', tier: 'pro' },
    { id: 'gemini-3-pro-preview', name: 'Gemini 3.0 Pro Preview', description: 'Advanced reasoning and large context', tier: 'pro' },
    { id: 'gemini-2.5-pro', name: 'Gemini 2.5 Pro', description: 'Deep reasoning, coding, and structured analysis', tier: 'pro' },
    { id: 'gemini-1.5-pro', name: 'Gemini 1.5 Pro', description: 'Extended context 2M tokens reasoning model', tier: 'pro' },
];

export const DEFAULT_CONFIG = {
    flashModel: 'gemini-3.6-flash',
    proModel: 'gemini-3.1-pro-preview',
    transcribeModel: 'gemini-3.8-flash',
    videoModel: 'gemini-omni-1.1-flash',
    imageModel: 'imagen-4.0-generate-001',
    imageEditorModel: 'gemini-3-pro-image-preview',
};

export const DEFAULT_TRANSCRIBE_MODELS: ModelOption[] = [
    { id: 'gemini-3.8-flash', name: 'Gemini 3.8 Flash (Multimodal Audio)', description: 'Fast, highly accurate speech recognition for all languages (Default)', tier: 'flash' },
    { id: 'gemini-3.6-flash', name: 'Gemini 3.6 Flash', description: 'Ultra-fast speech & audio transcription', tier: 'flash' },
    { id: 'gemini-3.5-transcribe', name: 'Gemini 3.5 Transcribe', description: 'Audio & Speech Transcription Model', tier: 'flash' },
];

export interface VideoModelOption {
    id: string;
    name: string;
    description: string;
    isOmni?: boolean;
    provider?: 'google' | 'openai';
    tier?: LLMMode;
    supportedAspectRatios?: string[];
    supportedResolutions?: string[];
    supportedDurations?: string[];
}

export const DEFAULT_VIDEO_MODELS: VideoModelOption[] = [
    { 
        id: 'gemini-omni-1.1-flash', 
        name: 'Gemini Omni 1.1 Flash (Interactions / Video, Audio, Multimodal)', 
        description: 'Newest multimodal video generator via Interactions API. Supports text-to-video, image-to-video, animation & video editing.', 
        isOmni: true,
        provider: 'google',
        tier: 'flash',
        supportedAspectRatios: ['16:9', '9:16', '1:1'],
        supportedResolutions: ['720p', '1080p'],
        supportedDurations: ['5s', '10s']
    },
    { 
        id: 'veo-2.0-generate-001', 
        name: 'Veo 2.0 (High Quality)', 
        description: 'Google Veo high-definition video generation model.', 
        isOmni: false,
        provider: 'google',
        tier: 'pro',
        supportedAspectRatios: ['16:9', '9:16'],
        supportedResolutions: ['720p', '1080p'],
        supportedDurations: ['5s']
    },
    { 
        id: 'veo-3.1-fast-generate-preview', 
        name: 'Veo 3.1 Fast Preview', 
        description: 'Fast preview video generation model.', 
        isOmni: false,
        provider: 'google',
        tier: 'flash',
        supportedAspectRatios: ['16:9', '9:16'],
        supportedResolutions: ['720p'],
        supportedDurations: ['5s']
    },
    { 
        id: 'veo-2.0-generate-preview-01-15', 
        name: 'Veo 2.0 Preview', 
        description: 'Veo experimental preview model.', 
        isOmni: false,
        provider: 'google',
        tier: 'flash',
        supportedAspectRatios: ['16:9', '9:16'],
        supportedResolutions: ['720p', '1080p'],
        supportedDurations: ['5s']
    }
];

export const STORAGE_KEY_FLASH_MODEL = 'settings_llm_flash_model';
export const STORAGE_KEY_PRO_MODEL = 'settings_llm_pro_model';
export const STORAGE_KEY_TRANSCRIBE_MODEL = 'settings_llm_transcribe_model';
export const STORAGE_KEY_VIDEO_MODEL = 'settings_llm_video_model';
export const STORAGE_KEY_IMAGE_MODEL = 'settings_image_model';
export const STORAGE_KEY_IMAGE_EDITOR_MODEL = 'settings_image_editor_model';
export const STORAGE_KEY_CUSTOM_MODELS = 'settings_llm_custom_models';

export const LLM_CONFIG_CHANGE_EVENT = 'llm-models-config-changed';

/**
 * Get all available Flash models (built-in + user added)
 */
export const getAvailableFlashModels = (): ModelOption[] => {
    try {
        const custom: ModelOption[] = JSON.parse(localStorage.getItem(STORAGE_KEY_CUSTOM_MODELS) || '[]');
        const customFlash = custom.filter(m => m.tier === 'flash');
        const customIds = new Set(customFlash.map(m => m.id));
        return [...DEFAULT_FLASH_MODELS.filter(m => !customIds.has(m.id)), ...customFlash];
    } catch {
        return DEFAULT_FLASH_MODELS;
    }
};

/**
 * Get all available Pro models (built-in + user added)
 */
export const getAvailableProModels = (): ModelOption[] => {
    try {
        const custom: ModelOption[] = JSON.parse(localStorage.getItem(STORAGE_KEY_CUSTOM_MODELS) || '[]');
        const customPro = custom.filter(m => m.tier === 'pro');
        const customIds = new Set(customPro.map(m => m.id));
        return [...DEFAULT_PRO_MODELS.filter(m => !customIds.has(m.id)), ...customPro];
    } catch {
        return DEFAULT_PRO_MODELS;
    }
};

/**
 * Add a custom model to the pool
 */
export const addCustomModel = (model: ModelOption): void => {
    try {
        const custom: ModelOption[] = JSON.parse(localStorage.getItem(STORAGE_KEY_CUSTOM_MODELS) || '[]');
        const filtered = custom.filter(m => m.id !== model.id);
        filtered.push(model);
        localStorage.setItem(STORAGE_KEY_CUSTOM_MODELS, JSON.stringify(filtered));
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to add custom model', e);
    }
};

/**
 * Get the currently configured Flash model ID
 */
export const getConfiguredFlashModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_FLASH_MODEL);
        if (saved && saved.trim()) {
            return saved.trim();
        }
    } catch {}
    return DEFAULT_CONFIG.flashModel;
};

/**
 * Set the Flash model ID
 */
export const setConfiguredFlashModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_FLASH_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save flash model', e);
    }
};

/**
 * Get the currently configured Pro model ID
 */
export const getConfiguredProModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_PRO_MODEL);
        if (saved && saved.trim()) {
            return saved.trim();
        }
    } catch {}
    return DEFAULT_CONFIG.proModel;
};

/**
 * Set the Pro model ID
 */
export const setConfiguredProModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_PRO_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save pro model', e);
    }
};

/**
 * Get all available audio transcription models
 */
export const getAvailableTranscribeModels = (): ModelOption[] => {
    try {
        const custom: ModelOption[] = JSON.parse(localStorage.getItem(STORAGE_KEY_CUSTOM_MODELS) || '[]');
        const customTranscribe = custom.filter(m => m.id.includes('transcribe'));
        const customIds = new Set(customTranscribe.map(m => m.id));
        return [...DEFAULT_TRANSCRIBE_MODELS.filter(m => !customIds.has(m.id)), ...customTranscribe];
    } catch {
        return DEFAULT_TRANSCRIBE_MODELS;
    }
};

/**
 * Get the currently configured audio transcription model ID
 */
export const getConfiguredTranscribeModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_TRANSCRIBE_MODEL);
        if (saved && saved.trim()) {
            return saved.trim();
        }
    } catch {}
    return DEFAULT_CONFIG.transcribeModel;
};

/**
 * Set the audio transcription model ID
 */
export const setConfiguredTranscribeModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_TRANSCRIBE_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save transcribe model', e);
    }
};

/**
 * Normalize any mode or model identifier into either 'flash' or 'pro'
 */
export const normalizeModelMode = (input: string | undefined | null): LLMMode => {
    if (!input) return 'flash';
    const lower = input.toLowerCase().trim();
    if (lower === 'pro' || lower.includes('pro')) {
        return 'pro';
    }
    return 'flash';
};

/**
 * Central Model Resolver:
 * Takes either a mode ('flash' | 'pro'), a legacy model name, or a specific model name,
 * and returns the exact Gemini model identifier configured for that mode.
 */
export const getModelForMode = (modeOrModel?: string | null): string => {
    if (!modeOrModel) {
        return getConfiguredFlashModel();
    }

    const trimmed = modeOrModel.trim();
    
    // Explicit 'flash' or 'pro' mode
    if (trimmed === 'flash') {
        return getConfiguredFlashModel();
    }
    if (trimmed === 'pro') {
        return getConfiguredProModel();
    }

    // Transcribe model aliases
    if (trimmed === 'gemini-3.5-transcribe' || trimmed === 'transcribe' || trimmed === 'audio-transcribe') {
        return getConfiguredTranscribeModel();
    }

    // Legacy flash aliases
    if (trimmed === 'gemini-3.7-flash' || trimmed === 'gemini-3.6-flash' || trimmed === 'gemini-3.5-flash' || trimmed === 'gemini-3.5-flash-lite' || trimmed === 'gemini-3-flash-preview' || trimmed === 'gemini-2.5-flash' || trimmed === 'gemini-2.0-flash' || trimmed === 'gemini-2.0-flash-lite' || trimmed === 'gemini-1.5-flash') {
        return getConfiguredFlashModel();
    }

    // Legacy pro aliases
    if (trimmed === 'gemini-3.1-pro-preview' || trimmed === 'gemini-3-pro-preview' || trimmed === 'gemini-2.5-pro' || trimmed === 'gemini-1.5-pro') {
        return getConfiguredProModel();
    }

    // If it contains "pro", resolve to configured Pro model unless it's an image model
    if (trimmed.includes('pro') && !trimmed.includes('image')) {
        return getConfiguredProModel();
    }

    // If it contains "flash" and not image, resolve to configured Flash model
    if (trimmed.includes('flash') && !trimmed.includes('image')) {
        return getConfiguredFlashModel();
    }

    // Return as-is for specific or image models (e.g. gemini-2.5-flash-image)
    return trimmed;
};

/**
 * Get human-readable label for a model mode
 */
export const getModelLabelForMode = (modeOrModel?: string | null): string => {
    const mode = normalizeModelMode(modeOrModel);
    const modelId = mode === 'pro' ? getConfiguredProModel() : getConfiguredFlashModel();
    const available = mode === 'pro' ? getAvailableProModels() : getAvailableFlashModels();
    const found = available.find(m => m.id === modelId);
    return found ? found.name : modelId;
};

/**
 * Get all available video generation models
 */
export const getAvailableVideoModels = (): VideoModelOption[] => {
    try {
        const custom: ModelOption[] = JSON.parse(localStorage.getItem(STORAGE_KEY_CUSTOM_MODELS) || '[]');
        const customVideo = custom.filter(m => m.id.includes('video') || m.id.includes('veo') || m.id.includes('omni'));
        const customIds = new Set(customVideo.map(m => m.id));
        const formattedCustom: VideoModelOption[] = customVideo.map(m => ({
            id: m.id,
            name: m.name,
            description: m.description,
            isOmni: m.id.includes('omni'),
            provider: 'google',
            tier: m.tier
        }));
        return [...DEFAULT_VIDEO_MODELS.filter(m => !customIds.has(m.id)), ...formattedCustom];
    } catch {
        return DEFAULT_VIDEO_MODELS;
    }
};

/**
 * Get the currently configured default video model ID
 */
export const getConfiguredVideoModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_VIDEO_MODEL);
        if (saved && saved.trim()) {
            return saved.trim();
        }
    } catch {}
    return DEFAULT_CONFIG.videoModel;
};

/**
 * Set the default video model ID
 */
export const setConfiguredVideoModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_VIDEO_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save video model', e);
    }
};

/**
 * Check if a model is an Omni model (requiring Interactions API)
 */
export const isOmniModel = (model?: string): boolean => {
    if (!model) return false;
    const lower = model.toLowerCase().trim();
    return lower.includes('omni') || lower === 'gemini-omni-1.1-flash' || lower.startsWith('gemini-omni');
};

/**
 * Get human-readable label for a video model
 */
export const getVideoModelLabel = (modelId?: string): string => {
    const id = modelId || getConfiguredVideoModel();
    const available = getAvailableVideoModels();
    const found = available.find(m => m.id === id);
    return found ? found.name : id;
};

/**
 * Get video model options for node dropdowns
 */
export const getVideoModelOptions = (): VideoModelOption[] => {
    return getAvailableVideoModels();
};

/**
 * Get the currently configured default Image model ID (for Image Output & Character Cards)
 */
export const getConfiguredImageModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_IMAGE_MODEL);
        if (saved && saved.trim()) {
            return saved.trim();
        }
    } catch {}
    return DEFAULT_CONFIG.imageModel;
};

/**
 * Set the default Image model ID
 */
export const setConfiguredImageModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_IMAGE_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save image model', e);
    }
};

/**
 * Get human-readable label for an Image Generation model
 */
export const getImageModelLabel = (modelId?: string): string => {
    const id = modelId || getConfiguredImageModel();
    const available = getImageModelOptions(true);
    const found = available.find(m => m.value === id);
    return found ? found.label : id;
};

/**
 * Resolve an image generation model: returns the configured default if not specified
 */
export const resolveImageModel = (modelId?: string): string => {
    if (modelId && modelId.trim()) {
        return modelId.trim();
    }
    return getConfiguredImageModel();
};

/**
 * Get the currently configured default AI Image Editor model ID
 */
export const getConfiguredImageEditorModel = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_IMAGE_EDITOR_MODEL);
        if (saved && saved.trim()) {
            // Check if saved model is valid for editor (must not be legacy imagen or dall-e)
            if (!saved.startsWith('imagen-') && !saved.startsWith('dall-e')) {
                return saved.trim();
            }
        }
    } catch {}
    return DEFAULT_CONFIG.imageEditorModel;
};

/**
 * Set the default AI Image Editor model ID
 */
export const setConfiguredImageEditorModel = (modelId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_IMAGE_EDITOR_MODEL, modelId.trim());
        notifyModelConfigChanged();
    } catch (e) {
        console.error('Failed to save image editor model', e);
    }
};

/**
 * Get human-readable label for an AI Image Editor model
 */
export const getImageEditorModelLabel = (modelId?: string): string => {
    const id = modelId || getConfiguredImageEditorModel();
    const available = getImageEditorModelOptions(true);
    const found = available.find(m => m.value === id);
    return found ? found.label : id;
};

/**
 * Resolve an image editor model: filters out legacy imagen & dall-e and falls back to configured editor model
 */
export const resolveImageEditorModel = (modelId?: string): string => {
    if (modelId && modelId.trim() && !modelId.startsWith('imagen-') && !modelId.startsWith('dall-e')) {
        return modelId.trim();
    }
    return getConfiguredImageEditorModel();
};

/**
 * Emit event on window so React components and hooks can reactively update
 */
export const notifyModelConfigChanged = (): void => {
    if (typeof window !== 'undefined') {
        window.dispatchEvent(new CustomEvent(LLM_CONFIG_CHANGE_EVENT, {
            detail: {
                flashModel: getConfiguredFlashModel(),
                proModel: getConfiguredProModel(),
                transcribeModel: getConfiguredTranscribeModel(),
                videoModel: getConfiguredVideoModel(),
                imageModel: getConfiguredImageModel(),
                imageEditorModel: getConfiguredImageEditorModel(),
            }
        }));
    }
};
```

## services/audioConfig.ts

```typescript
// Audio input and microphone configuration management

export const STORAGE_KEY_SELECTED_AUDIO_DEVICE = 'settings_selected_audio_device';
export const AUDIO_CONFIG_CHANGE_EVENT = 'audio-device-config-changed';

export interface AudioInputDevice {
    deviceId: string;
    label: string;
    groupId?: string;
}

/**
 * Get the currently selected audio input device ID (empty string means system default)
 */
export const getSelectedAudioDeviceId = (): string => {
    try {
        const saved = localStorage.getItem(STORAGE_KEY_SELECTED_AUDIO_DEVICE);
        return saved ? saved.trim() : '';
    } catch {
        return '';
    }
};

/**
 * Save the selected audio input device ID
 */
export const setSelectedAudioDeviceId = (deviceId: string): void => {
    try {
        localStorage.setItem(STORAGE_KEY_SELECTED_AUDIO_DEVICE, deviceId.trim());
        if (typeof window !== 'undefined') {
            window.dispatchEvent(new CustomEvent(AUDIO_CONFIG_CHANGE_EVENT, {
                detail: { deviceId: deviceId.trim() }
            }));
        }
    } catch (e) {
        console.error('Failed to save selected audio device:', e);
    }
};

/**
 * Build MediaTrackConstraints using selected device ID with graceful fallback
 */
export const getAudioMediaConstraints = (deviceId?: string): MediaTrackConstraints | boolean => {
    const id = deviceId !== undefined ? deviceId : getSelectedAudioDeviceId();
    if (id && id !== 'default') {
        return {
            deviceId: { exact: id },
            echoCancellation: true,
            noiseSuppression: true,
            autoGainControl: true,
        };
    }
    return {
        echoCancellation: true,
        noiseSuppression: true,
        autoGainControl: true,
    };
};
```

## electron/preload.js

```typescript
const { contextBridge, ipcRenderer } = require('electron');

contextBridge.exposeInMainWorld('electronAPI', {
  selectFolder: () => ipcRenderer.invoke('dialog:selectFolder'),
  selectDownloadFolder: () => ipcRenderer.invoke('dialog:selectFolder'),
  getDownloadPath: () => ipcRenderer.invoke('app:getDownloadPath'),
  showItemInFolder: (path) => ipcRenderer.invoke('shell:showItemInFolder', path),
  setDownloadPath: (path) => ipcRenderer.send('app:setDownloadPath', path),
  // Session Persistence on Disk for Electron
  saveSession: (sessionData) => ipcRenderer.invoke('session:save', sessionData),
  loadSession: () => ipcRenderer.invoke('session:load'),
  getSessionInfo: () => ipcRenderer.invoke('session:get-info'),
  openAutosaveFolder: () => ipcRenderer.invoke('session:open-folder'),
  listSessionBackups: () => ipcRenderer.invoke('session:list-backups'),
  restoreSessionBackup: (backupPath) => ipcRenderer.invoke('session:restore-backup', backupPath),
  readSessionBackup: (backupPath) => ipcRenderer.invoke('session:restore-backup', backupPath),
  clearSessionBackups: () => ipcRenderer.invoke('session:clear-backups'),
  // Listen for close request from Main
  onCloseRequested: (callback) => {
    const subscription = (event, ...args) => callback(...args);
    ipcRenderer.on('app:close-request', subscription);
    // Return unsubscribe function
    return () => ipcRenderer.removeListener('app:close-request', subscription);
  },
  // Listen for save and exit request from Main / Tray
  onSaveAndExitRequested: (callback) => {
    const subscription = (event, ...args) => callback(...args);
    ipcRenderer.on('app:save-and-exit', subscription);
    return () => ipcRenderer.removeListener('app:save-and-exit', subscription);
  },
  // Listen for download completion
  onDownloadComplete: (callback) => {
    const subscription = (event, data) => callback(data, event);
    ipcRenderer.on('app:download-complete', subscription);
    return () => ipcRenderer.removeListener('app:download-complete', subscription);
  },
  // Send force close signal to Main
  forceClose: () => ipcRenderer.send('app:force-close'),

  // Window control methods for custom titlebar and dragging
  moveBy: (deltaX, deltaY) => ipcRenderer.send('window:move-by', { deltaX, deltaY }),
  minimize: () => ipcRenderer.send('window:minimize'),
  maximize: () => ipcRenderer.send('window:maximize'),
  close: () => ipcRenderer.send('window:close'),
  bringToFront: () => ipcRenderer.send('window:bring-to-front'),
  focus: () => ipcRenderer.send('window:focus'),
  isMaximized: () => ipcRenderer.invoke('window:isMaximized'),
  onMaximizedChange: (callback) => {
    const subscription = (event, isMax) => callback(isMax);
    ipcRenderer.on('window:maximized-change', subscription);
    return () => ipcRenderer.removeListener('window:maximized-change', subscription);
  },

  // PIN (Always on Top) methods
  isAlwaysOnTop: () => ipcRenderer.invoke('window:is-always-on-top'),
  toggleAlwaysOnTop: () => ipcRenderer.invoke('window:toggle-always-on-top'),
  setAlwaysOnTop: (flag) => ipcRenderer.send('window:set-always-on-top', flag),
  onAlwaysOnTopChange: (callback) => {
    const subscription = (event, isTop) => callback(isTop);
    ipcRenderer.on('window:always-on-top-changed', subscription);
    return () => ipcRenderer.removeListener('window:always-on-top-changed', subscription);
  },

  // Batch API Status Sync
  syncBatchStatus: (status) => ipcRenderer.send('batch:sync-status', status),

  // System Tray methods
  minimizeToTray: () => ipcRenderer.send('tray:minimize-to-tray'),
  showWindow: () => ipcRenderer.send('tray:show-window'),
  getTraySettings: () => ipcRenderer.invoke('tray:get-settings'),
  setTraySettings: (settings) => ipcRenderer.invoke('tray:set-settings', settings),
  onTraySettingsUpdated: (callback) => {
    const subscription = (event, settings) => callback(settings);
    ipcRenderer.on('tray:settings-updated', subscription);
    return () => ipcRenderer.removeListener('tray:settings-updated', subscription);
  },
  onTrayAction: (callback) => {
    const subscription = (event, data) => callback(data);
    ipcRenderer.on('app:tray-action', subscription);
    return () => ipcRenderer.removeListener('app:tray-action', subscription);
  },

  // Detached Node Mini-App methods
  openNodeMiniApp: (options) => ipcRenderer.invoke('window:open-node-mini-app', options),
  closeNodeMiniApp: (nodeId) => ipcRenderer.invoke('window:close-node-mini-app', { nodeId }),
  onMiniAppClosed: (callback) => {
    const subscription = (event, data) => callback(data);
    ipcRenderer.on('node:mini-app-closed', subscription);
    return () => ipcRenderer.removeListener('node:mini-app-closed', subscription);
  },
  syncNodeAction: (payload) => ipcRenderer.send('node:sync-action', payload),
  onNodeSyncAction: (callback) => {
    const subscription = (event, payload) => callback(payload);
    ipcRenderer.on('node:sync-action', subscription);
    return () => ipcRenderer.removeListener('node:sync-action', subscription);
  }
});
```

## hooks/useEntityActions.ts — строки 258–323

```typescript
            [NodeType.POSE_CREATOR]: t('node.title.pose_creator'),
            [NodeType.THREE_D_GENERATOR]: t('node.title.three_d_generator' as any) || '3D Generation',
        };

        const newNode: Node = {
            id: newNodeId, type, position, title: title || titles[type] || 'New Node', value: '',
            width: 400, height: 300, isNewlyCreated: true
        };

        newNode.value = options.initialValue !== undefined ? options.initialValue : getEmptyValueForNodeType(newNode);

        switch (type) {
            case NodeType.IMAGE_EDITOR: newNode.width = 1420; newNode.height = 920; break;
            case NodeType.PROMPT_ANALYZER: newNode.width = 460; newNode.height = 1000; break;
            case NodeType.IMAGE_INPUT: newNode.width = 520; newNode.height = 920; break;
            case NodeType.IMAGE_ANALYZER: case NodeType.VIDEO_OUTPUT: newNode.width = 460; newNode.height = 680; break;
            case NodeType.PROMPT_PROCESSOR: newNode.width = 460; newNode.height = 410; break;
            case NodeType.VIDEO_PROMPT_PROCESSOR: newNode.width = 460; newNode.height = 410; break;
            case NodeType.IMAGE_OUTPUT:
                newNode.width = 520;
                newNode.height = 700;
                newNode.model = 'gemini-2.5-flash-image';
                newNode.autoDownload = true;
                break;
            case NodeType.GEMINI_CHAT: case NodeType.TRANSLATOR: newNode.width = 400; newNode.height = 640; break;
            case NodeType.NOTE: newNode.width = 460; newNode.height = 660; break;
            case NodeType.CHARACTER_ANALYZER: newNode.width = 460; newNode.height = 500; break;
            case NodeType.CHARACTER_CARD:
                newNode.width = 520;
                newNode.height = 960;
                newNode.collapsedHandles = true; // Default to collapsed outputs
                break;
            case NodeType.SCRIPT_GENERATOR: newNode.width = 500; newNode.height = 1000; break;
            case NodeType.SCRIPT_VIEWER: newNode.width = 500; newNode.height = 600; break;
            case NodeType.IMAGE_SEQUENCE_GENERATOR: newNode.width = 1400; newNode.height = 920; newNode.aspectRatio = '16:9'; break;
            case NodeType.PROMPT_SEQUENCE_EDITOR: newNode.width = 1300; newNode.height = 920; break;
            case NodeType.REROUTE_DOT: newNode.width = 60; newNode.height = 40; break;
            case NodeType.PROMPT_SANITIZER: newNode.width = 460; newNode.height = 280; break;
            case NodeType.DATA_READER: newNode.width = 400; newNode.height = 500; break;
            case NodeType.CHARACTER_GENERATOR: newNode.width = 520; newNode.height = 960; break;
            case NodeType.TEXT_INPUT: newNode.width = 460; newNode.height = 300; break;
            case NodeType.MEDIA_VIEWER: newNode.width = 500; newNode.height = 340; break;
            case NodeType.DATA_PROTECTION: newNode.width = 800; newNode.height = 600; break;
            case NodeType.VIDEO_EDITOR: newNode.width = 920; newNode.height = 640; break;
            case NodeType.POSE_CREATOR: newNode.width = 600; newNode.height = 800; break;
            case NodeType.THREE_D_GENERATOR: newNode.width = 780; newNode.height = 560; break;
            default: newNode.width = 460; newNode.height = 280;
        }

        if (options.alignToInput) {
            newNode.position = { x: position.x, y: position.y - newNode.height / 2 };
        } else if (options.centerNode) {
            const HEADER_HEIGHT = 40;
            newNode.position = { x: position.x - newNode.width / 2, y: position.y - HEADER_HEIGHT / 2 };
        } else {
            newNode.position = position;
        }

        setNodes(nds => [...nds, newNode]);
        return newNodeId;
    }, [nodeIdCounter, setNodes, t]);

    const handleDockNode = useCallback((nodeId: string, mode: DockMode, capturePosition?: Point) => {
        setNodes(currentNodes => currentNodes.map(node => {
            if (node.id === nodeId) {
                const finalCanvasPosition = capturePosition || node.position;
```

## hooks/useGlobalState.ts — строки 189–514

```typescript
        localStorage.setItem('settings_imageDropMenu', enabled ? 'true' : 'false');
    }, []);
    const [isHoverHighlightEnabled, setIsHoverHighlightEnabled] = useState(() => {
        const stored = localStorage.getItem('settings_hoverHighlight');
        return stored === null ? true : stored === 'true';
    });
    const [isBringToFrontOnHoverEnabled, setIsBringToFrontOnHoverEnabled] = useState(() => {
        const stored = localStorage.getItem('settings_bringToFrontOnHover');
        return stored === null ? true : stored === 'true';
    });
    const [nodeAnimationMode, setNodeAnimationMode] = useState(() => localStorage.getItem('settings_nodeAnimationMode') || 'pulse');
    const [isConnectionAnimationEnabled, setIsConnectionAnimationEnabled] = useState(() => {
        const stored = localStorage.getItem('settings_connectionAnimation');
        return stored === null ? true : stored === 'true';
    });
    const [connectionOpacity, setConnectionOpacity] = useState(() => {
        const stored = localStorage.getItem('settings_connectionOpacity');
        return stored === null ? 0.4 : parseFloat(stored) || 0.4;
    });
    const [connectionAnimationStyle, setConnectionAnimationStyleState] = useState<ConnectionAnimationStyle>(() => {
        return (localStorage.getItem('settings_connectionAnimationStyle') as ConnectionAnimationStyle) || 'cyber_tron';
    });
    const [connectionAnimationConfig, setConnectionAnimationConfigState] = useState<ConnectionAnimationConfig>(() => {
        try {
            const saved = localStorage.getItem('settings_connectionAnimationConfig');
            if (saved) {
                const parsed = JSON.parse(saved);
                return { ...DEFAULT_CONNECTION_ANIMATION_CONFIG, ...parsed };
            }
        } catch (e) {
            console.error('Failed to parse connection animation config', e);
        }
        return DEFAULT_CONNECTION_ANIMATION_CONFIG;
    });

    const setConnectionAnimationStyle = useCallback((style: ConnectionAnimationStyle) => {
        setConnectionAnimationStyleState(style);
        localStorage.setItem('settings_connectionAnimationStyle', style);
        setConnectionAnimationConfigState(prev => {
            const updated = { ...prev, style };
            try {
                localStorage.setItem('settings_connectionAnimationConfig', JSON.stringify(updated));
            } catch (e) {
                console.error('Failed to save connection animation config', e);
            }
            return updated;
        });
    }, []);

    const setConnectionAnimationConfig = useCallback((configOrUpdater: React.SetStateAction<ConnectionAnimationConfig>) => {
        setConnectionAnimationConfigState(prev => {
            const next = typeof configOrUpdater === 'function' ? configOrUpdater(prev) : configOrUpdater;
            try {
                localStorage.setItem('settings_connectionAnimationConfig', JSON.stringify(next));
                if (next.style) {
                    localStorage.setItem('settings_connectionAnimationStyle', next.style);
                    setConnectionAnimationStyleState(next.style);
                }
            } catch (e) {
                console.error('Failed to save connection animation config', e);
            }
            return next;
        });
    }, []);

    const updateConnectionAnimationConfig = useCallback((partial: Partial<ConnectionAnimationConfig>) => {
        setConnectionAnimationConfigState(prev => {
            const updated = { ...prev, ...partial };
            try {
                localStorage.setItem('settings_connectionAnimationConfig', JSON.stringify(updated));
                if (partial.style) {
                    localStorage.setItem('settings_connectionAnimationStyle', partial.style);
                    setConnectionAnimationStyleState(partial.style);
                }
            } catch (e) {
                console.error('Failed to save connection animation config', e);
            }
            return updated;
        });
    }, []);

    const resetConnectionAnimationConfig = useCallback(() => {
        setConnectionAnimationConfigState(DEFAULT_CONNECTION_ANIMATION_CONFIG);
        setConnectionAnimationStyleState(DEFAULT_CONNECTION_ANIMATION_CONFIG.style);
        try {
            localStorage.setItem('settings_connectionAnimationConfig', JSON.stringify(DEFAULT_CONNECTION_ANIMATION_CONFIG));
            localStorage.setItem('settings_connectionAnimationStyle', DEFAULT_CONNECTION_ANIMATION_CONFIG.style);
        } catch (e) {
            console.error('Failed to reset connection animation config', e);
        }
    }, []);

    const [isConnectionConfigOpen, setIsConnectionConfigOpen] = useState(false);
    const [autoSaveInterval, setAutoSaveIntervalState] = useState<number>(() => {
        const stored = localStorage.getItem('settings_autoSaveInterval');
        return stored === null ? 60 : parseInt(stored, 10);
    });

    const setAutoSaveInterval = useCallback((val: number) => {
        setAutoSaveIntervalState(val);
        localStorage.setItem('settings_autoSaveInterval', val.toString());
    }, []);

    // Auto-Save History Limit (0 = Unlimited, or 3, 5, 10, 15, 20, 30, 50)
    const [autoSaveHistoryLimit, setAutoSaveHistoryLimitState] = useState<number>(() => {
        const stored = localStorage.getItem('settings_autoSaveHistoryLimit');
        return stored === null ? 5 : parseInt(stored, 10);
    });

    const setAutoSaveHistoryLimit = useCallback((limit: number) => {
        setAutoSaveHistoryLimitState(limit);
        localStorage.setItem('settings_autoSaveHistoryLimit', limit.toString());
    }, []);

    // Auto-Save Session Count Limit (1 to 5, default 2)
    const [autoSaveSessionLimit, setAutoSaveSessionLimitState] = useState<number>(() => {
        const stored = localStorage.getItem('settings_autoSaveSessionLimit');
        return stored === null ? 2 : Math.max(1, Math.min(5, parseInt(stored, 10)));
    });

    const setAutoSaveSessionLimit = useCallback((limit: number) => {
        const val = Math.max(1, Math.min(5, limit));
        setAutoSaveSessionLimitState(val);
        localStorage.setItem('settings_autoSaveSessionLimit', val.toString());
    }, []);

    // Theme Settings
    const [currentTheme, setCurrentTheme] = useState<Theme>(() => {
        return (localStorage.getItem('settings_theme') as Theme) || 'cyan';
    });

    const setTheme = useCallback((theme: Theme) => {
        setCurrentTheme(theme);
        localStorage.setItem('settings_theme', theme);
        document.documentElement.setAttribute('data-theme', theme);
    }, []);

    // Canvas Background Color Mode (static dark blue vs dynamic theme-matched)
    const [canvasColorMode, setCanvasColorModeState] = useState<CanvasColorMode>(() => {
        return (localStorage.getItem('settings_canvasColorMode') as CanvasColorMode) || 'dynamic';
    });

    const setCanvasColorMode = useCallback((mode: CanvasColorMode) => {
        setCanvasColorModeState(mode);
        localStorage.setItem('settings_canvasColorMode', mode);
        document.documentElement.setAttribute('data-canvas-bg', mode);
    }, []);

    // Text Fields / Inputs Background Color Mode (static dark blue vs dynamic theme-matched)
    const [inputColorMode, setInputColorModeState] = useState<InputColorMode>(() => {
        return (localStorage.getItem('settings_inputColorMode') as InputColorMode) || 'dynamic';
    });

    const setInputColorMode = useCallback((mode: InputColorMode) => {
        setInputColorModeState(mode);
        localStorage.setItem('settings_inputColorMode', mode);
        document.documentElement.setAttribute('data-input-bg', mode);
    }, []);

    // Panel Style & Auto-hide Settings
    const [panelStyle, setPanelStyleState] = useState<PanelStyle>(() => {
        return (localStorage.getItem('settings_panelStyle') as PanelStyle) || 'modern';
    });

    const setPanelStyle = useCallback((style: PanelStyle) => {
        setPanelStyleState(style);
        localStorage.setItem('settings_panelStyle', style);
    }, []);

    const [isPanelAutoHide, setIsPanelAutoHideState] = useState<boolean>(() => {
        const stored = localStorage.getItem('settings_panelAutoHide');
        return stored === null ? true : stored === 'true';
    });

    const setIsPanelAutoHide = useCallback((autoHide: boolean) => {
        setIsPanelAutoHideState(autoHide);
        localStorage.setItem('settings_panelAutoHide', autoHide ? 'true' : 'false');
    }, []);

    // Top Panel Animation Mode
    const [panelAnimation, setPanelAnimationState] = useState<PanelAnimation>(() => {
        return (localStorage.getItem('settings_panelAnimation') as PanelAnimation) || 'shimmer';
    });

    const setPanelAnimation = useCallback((anim: PanelAnimation) => {
        setPanelAnimationState(anim);
        localStorage.setItem('settings_panelAnimation', anim);
    }, []);

    // Theme Adaptive for Panel Animation
    const [isPanelAnimationAdaptive, setIsPanelAnimationAdaptiveState] = useState<boolean>(() => {
        const stored = localStorage.getItem('settings_panelAnimationAdaptive');
        return stored === null ? true : stored === 'true';
    });

    const setIsPanelAnimationAdaptive = useCallback((adaptive: boolean) => {
        setIsPanelAnimationAdaptiveState(adaptive);
        localStorage.setItem('settings_panelAnimationAdaptive', adaptive ? 'true' : 'false');
    }, []);

    // Panel Animation Config Parameters (Bubbles, Cyber Grid, etc.)
    const [panelAnimationConfig, setPanelAnimationConfigState] = useState<PanelAnimationConfig>(() => {
        try {
            const saved = localStorage.getItem('settings_panelAnimationConfig');
            if (saved) {
                const parsed = JSON.parse(saved);
                return {
                    shapes_bubbles: { ...DEFAULT_BUBBLE_CONFIG, ...(parsed.shapes_bubbles || {}) },
                    shapes_cyber: { ...DEFAULT_CYBER_CONFIG, ...(parsed.shapes_cyber || {}) },
                };
            }
        } catch (e) {
            console.error('Failed to parse panel animation config', e);
        }
        return DEFAULT_PANEL_ANIMATION_CONFIG;
    });

    const setPanelAnimationConfig = useCallback((configOrUpdater: React.SetStateAction<PanelAnimationConfig>) => {
        setPanelAnimationConfigState(prev => {
            const next = typeof configOrUpdater === 'function' ? configOrUpdater(prev) : configOrUpdater;
            try {
                localStorage.setItem('settings_panelAnimationConfig', JSON.stringify(next));
            } catch (e) {
                console.error('Failed to save panel animation config', e);
            }
            return next;
        });
    }, []);

    const updatePanelAnimationConfig = useCallback(<K extends keyof PanelAnimationConfig>(
        animKey: K,
        partial: Partial<PanelAnimationConfig[K]>
    ) => {
        setPanelAnimationConfigState(prev => {
            const updated = {
                ...prev,
                [animKey]: {
                    ...prev[animKey],
                    ...partial,
                },
            };
            try {
                localStorage.setItem('settings_panelAnimationConfig', JSON.stringify(updated));
            } catch (e) {
                console.error('Failed to save panel animation config', e);
            }
            return updated;
        });
    }, []);

    const resetPanelAnimationConfig = useCallback((animKey?: keyof PanelAnimationConfig) => {
        setPanelAnimationConfigState(prev => {
            let updated: PanelAnimationConfig;
            if (animKey === 'shapes_bubbles') {
                updated = { ...prev, shapes_bubbles: { ...DEFAULT_BUBBLE_CONFIG } };
            } else if (animKey === 'shapes_cyber') {
                updated = { ...prev, shapes_cyber: { ...DEFAULT_CYBER_CONFIG } };
            } else {
                updated = {
                    shapes_bubbles: { ...DEFAULT_BUBBLE_CONFIG },
                    shapes_cyber: { ...DEFAULT_CYBER_CONFIG },
                };
            }
            try {
                localStorage.setItem('settings_panelAnimationConfig', JSON.stringify(updated));
            } catch (e) {
                console.error('Failed to reset panel animation config', e);
            }
            return updated;
        });
    }, []);

    // Parameters Dialog Modal State
    const [isPanelAnimationConfigOpen, setIsPanelAnimationConfigOpen] = useState(false);
    const [panelAnimationConfigActiveTab, setPanelAnimationConfigActiveTab] = useState<keyof PanelAnimationConfig>('shapes_bubbles');

    const openPanelAnimationConfig = useCallback((anim?: PanelAnimation) => {
        if (anim === 'shapes_cyber') {
            setPanelAnimationConfigActiveTab('shapes_cyber');
        } else if (anim === 'shapes_bubbles') {
            setPanelAnimationConfigActiveTab('shapes_bubbles');
        } else if (panelAnimation === 'shapes_cyber') {
            setPanelAnimationConfigActiveTab('shapes_cyber');
        } else {
            setPanelAnimationConfigActiveTab('shapes_bubbles');
        }
        setIsPanelAnimationConfigOpen(true);
    }, [panelAnimation]);

    // Cursor Skin Setting
    const [cursorSkin, setCursorSkinState] = useState<CursorSkin>(() => {
        return (localStorage.getItem('settings_cursorSkin') as CursorSkin) || 'default';
    });

    const setCursorSkin = useCallback((skin: CursorSkin) => {
        setCursorSkinState(skin);
        localStorage.setItem('settings_cursorSkin', skin);
        document.documentElement.setAttribute('data-cursor-skin', skin);
    }, []);

    // Cursor Click Feedback Effect Setting
    const [isCursorEffectEnabled, setIsCursorEffectEnabledState] = useState<boolean>(() => {
        const stored = localStorage.getItem('settings_cursorEffect');
        return stored === null ? false : stored === 'true';
    });

    const setIsCursorEffectEnabled = useCallback((enabled: boolean) => {
        setIsCursorEffectEnabledState(enabled);
        localStorage.setItem('settings_cursorEffect', enabled ? 'true' : 'false');
    }, []);

    // Apply theme & cursor & canvas mode on mount/change
    useEffect(() => {
        document.documentElement.setAttribute('data-theme', currentTheme);
    }, [currentTheme]);

    useEffect(() => {
        document.documentElement.setAttribute('data-canvas-bg', canvasColorMode);
    }, [canvasColorMode]);

    useEffect(() => {
        document.documentElement.setAttribute('data-input-bg', inputColorMode);
    }, [inputColorMode]);

    useEffect(() => {
        document.documentElement.setAttribute('data-cursor-skin', cursorSkin);
```

## components/nodes/ThreeDGenerationNode.tsx — строки 15–72

```typescript
export interface ThreeDNodeState {
    mode: 'image_to_3d' | 'multiview_to_3d';
    modelVersion: string;
    texture: boolean;
    textureQuality: TripoTextureQuality;
    textureAlignment: TripoTextureAlignment;
    pbr: boolean;
    quadMesh: boolean;
    faceLimit?: number;
    modelSeed?: number;
    textureSeed?: number;
    prompt: string;
    image: string | null;
    multiview: {
        front: string | null;
        left: string | null;
        back: string | null;
        right: string | null;
    };
    taskId?: string;
    status: 'idle' | 'uploading' | 'queued' | 'running' | 'success' | 'failed' | 'cancelled';
    progress: number;
    statusMessage?: string;
    errorMessage?: string;
    modelUrl?: string;
    thumbnailUrl?: string;
    renderedImageUrl?: string;
    activeTab: 'preview3d' | 'rendered' | 'settings';
    autoRotate: boolean;
    wireframe: boolean;
    modelBg: string;
}

const DEFAULT_STATE: ThreeDNodeState = {
    mode: 'multiview_to_3d',
    modelVersion: 'v2.5-20250123',
    texture: true,
    textureQuality: 'standard',
    textureAlignment: 'original_image',
    pbr: true,
    quadMesh: false,
    faceLimit: undefined,
    modelSeed: undefined,
    textureSeed: undefined,
    prompt: '',
    image: null,
    multiview: {
        front: null,
        left: null,
        back: null,
        right: null
    },
    status: 'idle',
    progress: 0,
    activeTab: 'preview3d',
    autoRotate: true,
    wireframe: false,
    modelBg: '#1e293b'
```

