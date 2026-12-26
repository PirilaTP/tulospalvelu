/**
 * Payload types of the Tulospalvelu live API.
 * See live-mqtt/MQTT-API.md — these mirror it field for field.
 */

export type CompetitorStatus =
  | 'REGISTERED'
  | 'FINISHED'
  | 'DNS'
  | 'DNF'
  | 'DSQ'
  | 'NOT_COMPETING';

export interface EventInfo {
  eventId: string;
  /** "relay" for a relay competition; absent for an individual one. */
  type?: string;
  name: string;
  discipline: string;
  stage: number;
  eventDate: string;
  timezone: string;
  apiVersion: string;
  generatedAt: number;
}

export interface OnlineStatus {
  online: boolean;
  connectedToTimingSystem: boolean;
  since: number;
}

export interface ControlInfo {
  order: number;
  code: number | null;
  distanceKm: number | null;
  isPublic: boolean;
}

export interface ClassInfo {
  classId: string;
  competitors: number;
  controls: ControlInfo[];
}

export interface Split {
  /** 0 = finish, 1..N = intermediate point in course order. */
  order: number;
  code: number | null;
  timeMs: number;
  position: number | null;
  timeOfDay: number | null;
  behindLeaderMs: number | null;
}

export interface Competitor {
  kilpno: number;
  classId: string;
  firstName: string;
  lastName: string;
  club: string;
  clubShort: string;
  status: CompetitorStatus;
  startTime: number | null;
  finishTime: number | null;
  totalTimeMs: number | null;
  position: number | null;
  behindLeaderMs: number | null;
  splits: Split[];
  updatedAt: number;
  seq: number;
}

export interface Passing {
  eventId: string;
  /** 'start' | 'finish' | '1'..'N' */
  control: string;
  order: number;
  code: number | null;
  kilpno: number;
  classId: string;
  firstName: string;
  lastName: string;
  club: string;
  timeMs: number | null;
  timeOfDay: number | null;
  position: number | null;
  behindLeaderMs: number | null;
  leaderKilpno: number | null;
  receivedAt: number;
  seq: number;
}

export const FINISH_ORDER = 0;

/**
 * Timing points to offer for a class, as the union of what the class metadata
 * declares and what has actually been seen in competitors' splits.
 *
 * <p>Metadata alone is not enough: `<Intermediaries>` in KilpSrj.xml is often
 * left empty even when the finish crew records intermediate times, and a point
 * added mid-event would otherwise be invisible until the class topic is
 * republished. Returns intermediates in course order, finish last.
 */
export function availableOrders(
  controls: ControlInfo[],
  competitors: Iterable<Competitor>,
): number[] {
  const orders = new Set<number>([FINISH_ORDER]);
  for (const c of controls) orders.add(c.order);
  for (const c of competitors) for (const s of c.splits) orders.add(s.order);
  return [...orders].sort((a, b) =>
    a === FINISH_ORDER ? 1 : b === FINISH_ORDER ? -1 : a - b);
}

/** Label for a timing point order, as shown in the UI. */
export function controlLabel(order: number): string {
  if (order === FINISH_ORDER) return 'Maali';
  if (order === -1) return 'Lähtö';
  return `Väliaika ${order}`;
}

// --- Relay (MQTT-API.md, "Relay") --------------------------------------------

export interface RelayLegInfo {
  leg: number;
  distanceKm: number | null;
  controls: ControlInfo[];
}

export interface RelayClassInfo {
  classId: string;
  teams: number;
  startTime: string;
  legs: RelayLegInfo[];
}

/** A point of a leg: control "1", "2", ... or "finish" (the changeover). */
export interface RelaySplit {
  control: string;
  order: number;
  legTimeMs: number | null;
  teamTimeMs: number | null;
  timeOfDay: number | null;
  legPosition: number | null;
  teamPosition: number | null;
  behindMs: number | null;
}

export interface RelayTeamLeg {
  leg: number;
  firstName: string;
  lastName: string;
  status: string;
  startTimeOfDay: number | null;
  legTimeMs: number | null;
  legPosition: number | null;
  splits: RelaySplit[];
}

export interface RelayTeam {
  eventId: string;
  bib: number;
  classId: string;
  name: string;
  club: string;
  status: string;
  leg: number | null;
  control: string | null;
  teamTimeMs: number | null;
  position: number | null;
  behindMs: number | null;
  legs: RelayTeamLeg[];
  seq: number;
}

export interface RelayPassing {
  eventId: string;
  classId: string;
  bib: number;
  teamName: string;
  leg: number;
  control: string;
  order: number;
  firstName: string;
  lastName: string;
  legTimeMs: number | null;
  legPosition: number | null;
  teamTimeMs: number | null;
  teamPosition: number | null;
  behindMs: number | null;
  timeOfDay: number | null;
  receivedAt: number;
  seq: number;
}

// --- Summary (meta/summary) ---------------------------------------------------

/** How far the competition is; teams in a relay, competitors otherwise. */
export interface SummaryCounts {
  classId: string | null;
  entries: number;
  notStarted: number;
  onCourse: number;
  finished: number;
  dns: number;
  dnf: number;
  dsq: number;
  open: number;
}

export interface Summary {
  eventId: string;
  type: string;
  total: SummaryCounts;
  classes: SummaryCounts[];
}
